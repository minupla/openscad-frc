/*
 *  OpenSCAD (www.openscad.org)
 *  Copyright (C) 2026      The OpenSCAD Developers
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  As a special exception, you have permission to link this program
 *  with the CGAL library and distribute executables, as long as you
 *  follow the requirements of the GNU GPL in regard to all of the
 *  software in the executable aside from CGAL itself.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "geometry/CncPlateExporter.h"

#include <catch2/catch_all.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "core/CurveDiscretizer.h"
#include "core/Builtins.h"
#include "core/parsersettings.h"
#include "geometry/PolySet.h"
#include "geometry/Polygon2d.h"
#include "glview/RenderSettings.h"
#include "platform/PlatformUtils.h"
#ifdef ENABLE_MANIFOLD
#include <manifold/manifold.h>

#include "geometry/manifold/ManifoldGeometry.h"
#endif
#include "io/DxfData.h"
#include "utils/scope_guard.hpp"

#ifdef ENABLE_MANIFOLD

namespace fs = std::filesystem;

namespace {

fs::path makeTempTestDir(const std::string& prefix)
{
  static const bool initialized = []() {
    const auto testsDir = fs::path(OPENSCAD_TEST_DATA_DIR).parent_path();
    PlatformUtils::registerApplicationPath(testsDir.generic_string());
    Builtins::initialize();
    parser_init();
    RenderSettings::inst()->backend3D = RenderBackend3D::ManifoldBackend;
    return true;
  }();
  (void)initialized;

  std::random_device rd;
  const fs::path dir = fs::temp_directory_path() / (prefix + "_" + std::to_string(rd()));
  fs::create_directories(dir);
  return dir;
}

std::string readFileString(const fs::path& p)
{
  std::ifstream ifs(p, std::ios::binary);
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

const nlohmann::json *findLayerJson(const nlohmann::json& report, const std::string& name)
{
  if (!report.contains("layers") || !report["layers"].is_array()) return nullptr;
  for (const auto& l : report["layers"]) {
    if (l.value("name", "") == name) return &l;
  }
  return nullptr;
}

const DxfLayer *findDxfLayer(const std::vector<DxfLayer>& layers, const std::string& name)
{
  for (const auto& l : layers) {
    if (l.name == name) return &l;
  }
  return nullptr;
}

bool pointInOutline(const Outline2d& o, const Vector2d& pt)
{
  bool inside = false;
  const size_t n = o.vertices.size();
  for (size_t i = 0, j = n - 1; i < n; j = i++) {
    const auto& pi = o.vertices[i];
    const auto& pj = o.vertices[j];
    const bool intersect = ((pi.y() > pt.y()) != (pj.y() > pt.y())) &&
                           (pt.x() < (pj.x() - pi.x()) * (pt.y() - pi.y()) / (pj.y() - pi.y()) + pi.x());
    if (intersect) inside = !inside;
  }
  return inside;
}

bool pointInPolygon2d(const Polygon2d& poly, const Vector2d& pt)
{
  int winding = 0;
  for (const auto& o : poly.outlines()) {
    if (pointInOutline(o, pt)) {
      winding += o.positive ? 1 : -1;
    }
  }
  return winding > 0;
}

}  // namespace

TEST_CASE("CncPlateExporter slices multi-depth plates and round-trips through DxfData", "[cnc]")
{
  const fs::path tmpDir = makeTempTestDir("openscad_cnc_slices");
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  // 100 x 60 x 10 mm plate with 4x Ø6mm through holes, 20x20x2mm pocket, and 15x15x4mm pocket
  manifold::Manifold m = manifold::Manifold::Cube({100.0, 60.0, 10.0});
  for (const double hx : {10.0, 90.0}) {
    for (const double hy : {10.0, 50.0}) {
      m -= manifold::Manifold::Cylinder(14.0, 3.0, 3.0, 32).Translate({hx, hy, -2.0});
    }
  }
  m -= manifold::Manifold::Cube({20.0, 20.0, 3.0}).Translate({25.0, 20.0, 8.0});  // depth = 2 mm
  m -= manifold::Manifold::Cube({15.0, 15.0, 5.0}).Translate({60.0, 22.5, 6.0});  // depth = 4 mm

  const auto geom = std::make_shared<ManifoldGeometry>(m);
  const fs::path dxfPath = tmpDir / "test_plate.dxf";
  CncPlateOptions opts;
  opts.export_svg = true;

  const auto res = exportSingleCncPlate(geom, "test_plate", dxfPath, opts);
  REQUIRE(res.ok);
  REQUIRE(fs::exists(dxfPath));
  REQUIRE(fs::exists(tmpDir / "test_plate.svg"));

  const std::string dxfText = readFileString(dxfPath);
  CHECK_THAT(dxfText, Catch::Matchers::ContainsSubstring("$INSUNITS"));
  CHECK_THAT(dxfText, Catch::Matchers::ContainsSubstring("OUTLINE"));
  CHECK_THAT(dxfText, Catch::Matchers::ContainsSubstring("THROUGH_HOLES"));
  CHECK_THAT(dxfText, Catch::Matchers::ContainsSubstring("POCKET_2mm"));
  CHECK_THAT(dxfText, Catch::Matchers::ContainsSubstring("POCKET_4mm"));

  CHECK(res.report["thickness_mm"] == Catch::Approx(10.0).epsilon(1e-3));
  CHECK(res.report["flipped_for_pockets"] == false);
  REQUIRE(res.report["detected_holes"].size() == 1);
  CHECK(res.report["detected_holes"][0]["diameter_mm"] == Catch::Approx(6.0).epsilon(0.05));
  CHECK(res.report["detected_holes"][0]["count"] == 4);

  // Disjoint pockets must NOT duplicate onto the shallower layer:
  const auto *p2 = findLayerJson(res.report, "POCKET_2mm");
  const auto *p4 = findLayerJson(res.report, "POCKET_4mm");
  REQUIRE(p2 != nullptr);
  REQUIRE(p4 != nullptr);
  CHECK((*p2)["area_mm2"].get<double>() == Catch::Approx(400.0).epsilon(1e-2));
  CHECK((*p4)["area_mm2"].get<double>() == Catch::Approx(225.0).epsilon(1e-2));

  // Verify round-trip via OpenSCAD's own DxfData reader per layer
  DxfData dOutline(CurveDiscretizer(32), dxfPath.generic_string(), "OUTLINE");
  const auto pOutline = dOutline.toPolygon2d();
  REQUIRE(pOutline != nullptr);
  CHECK(std::abs(pOutline->area()) == Catch::Approx(6000.0).epsilon(1e-2));

  DxfData dHoles(CurveDiscretizer(32), dxfPath.generic_string(), "THROUGH_HOLES");
  const auto pHoles = dHoles.toPolygon2d();
  REQUIRE(pHoles != nullptr);
  CHECK(pHoles->outlines().size() == 4);

  DxfData dP2(CurveDiscretizer(32), dxfPath.generic_string(), "POCKET_2mm");
  const auto pDxf2 = dP2.toPolygon2d();
  REQUIRE(pDxf2 != nullptr);
  CHECK(std::abs(pDxf2->area()) == Catch::Approx(400.0).epsilon(1e-2));

  DxfData dP4(CurveDiscretizer(32), dxfPath.generic_string(), "POCKET_4mm");
  const auto pDxf4 = dP4.toPolygon2d();
  REQUIRE(pDxf4 != nullptr);
  CHECK(std::abs(pDxf4->area()) == Catch::Approx(225.0).epsilon(1e-2));
}

TEST_CASE("CncPlateExporter handles stepped counterbores and uncut boss islands", "[cnc]")
{
  const fs::path tmpDir = makeTempTestDir("openscad_cnc_counterbore");
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  // 80 x 80 x 10 mm plate:
  // Shallow 40x40x2mm counterbore [20..60]x[20..60], with an uncut 10x10 boss island [35..45] at top,
  // plus a deeper concentric pocket around x=[22..32], y=[22..58], depth=5mm (below 2mm step).
  manifold::Manifold m = manifold::Manifold::Cube({80.0, 80.0, 10.0});
  manifold::Manifold topCut = manifold::Manifold::Cube({40.0, 40.0, 3.0}).Translate({20.0, 20.0, 8.0}) -
                              manifold::Manifold::Cube({10.0, 10.0, 4.0}).Translate({35.0, 35.0, 7.5});
  m -= topCut;
  m -= manifold::Manifold::Cube({10.0, 36.0, 6.0}).Translate({22.0, 22.0, 5.0});

  const auto geom = std::make_shared<ManifoldGeometry>(m);
  const auto res = exportSingleCncPlate(geom, "cbore", tmpDir / "cbore.dxf", CncPlateOptions{});
  REQUIRE(res.ok);

  const auto *p2 = findLayerJson(res.report, "POCKET_2mm");
  const auto *p5 = findLayerJson(res.report, "POCKET_5mm");
  REQUIRE(p2 != nullptr);
  REQUIRE(p5 != nullptr);
  // 40*40 - 10*10 = 1500 mm^2 for the shallow counterbore with island boss
  CHECK((*p2)["area_mm2"].get<double>() == Catch::Approx(1500.0).epsilon(1e-2));
  // 10*36 = 360 mm^2 for deeper step
  CHECK((*p5)["area_mm2"].get<double>() == Catch::Approx(360.0).epsilon(1e-2));
}

TEST_CASE("CncPlateExporter auto-orients YZ, tilted, and upside-down pocketed plates", "[cnc]")
{
  const fs::path tmpDir = makeTempTestDir("openscad_cnc_orient");
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  // 120 x 50 x 8 mm plate with a 30x20x2.5mm pocket cut from top Z=8
  manifold::Manifold base = manifold::Manifold::Cube({120.0, 50.0, 8.0});
  base -= manifold::Manifold::Cube({30.0, 20.0, 3.0}).Translate({45.0, 15.0, 5.5});

  CncPlateOptions opts;
  const auto resRef =
    exportSingleCncPlate(std::make_shared<ManifoldGeometry>(base), "ref", tmpDir / "ref.dxf", opts);
  REQUIRE(resRef.ok);
  CHECK(resRef.report["size_2d_mm"][0].get<double>() == Catch::Approx(120.0).epsilon(1e-2));
  CHECK(resRef.report["size_2d_mm"][1].get<double>() == Catch::Approx(50.0).epsilon(1e-2));
  CHECK(resRef.report["thickness_mm"].get<double>() == Catch::Approx(8.0).epsilon(1e-2));

  // Rotate 90 deg around Y (now standing in YZ plane)
  const auto resYz = exportSingleCncPlate(
    std::make_shared<ManifoldGeometry>(base.Rotate(0.0, 90.0, 0.0)), "yz", tmpDir / "yz.dxf", opts);
  REQUIRE(resYz.ok);
  CHECK(resYz.report["size_2d_mm"][0].get<double>() == Catch::Approx(120.0).epsilon(1e-2));
  CHECK(resYz.report["size_2d_mm"][1].get<double>() == Catch::Approx(50.0).epsilon(1e-2));
  CHECK(resYz.report["thickness_mm"].get<double>() == Catch::Approx(8.0).epsilon(1e-2));
  CHECK(findLayerJson(resYz.report, "POCKET_2.5mm") != nullptr);

  // Tilted 37 deg around X and 23 deg around Z
  const auto resTilt = exportSingleCncPlate(
    std::make_shared<ManifoldGeometry>(base.Rotate(37.0, 0.0, 23.0)), "tilt", tmpDir / "tilt.dxf", opts);
  REQUIRE(resTilt.ok);
  CHECK(resTilt.report["size_2d_mm"][0].get<double>() == Catch::Approx(120.0).epsilon(0.1));
  CHECK(resTilt.report["size_2d_mm"][1].get<double>() == Catch::Approx(50.0).epsilon(0.1));
  CHECK(resTilt.report["thickness_mm"].get<double>() == Catch::Approx(8.0).epsilon(0.05));
  const auto *pTilt = findLayerJson(resTilt.report, "POCKET_2.5mm");
  REQUIRE(pTilt != nullptr);
  CHECK((*pTilt)["area_mm2"].get<double>() == Catch::Approx(600.0).epsilon(1e-2));

  // Flipped 180 deg upside-down so pockets initially face -Z -> must auto-flip pocket-side up
  const auto resFlipped = exportSingleCncPlate(
    std::make_shared<ManifoldGeometry>(base.Rotate(180.0, 0.0, 0.0)), "flip", tmpDir / "flip.dxf", opts);
  REQUIRE(resFlipped.ok);
  CHECK(resFlipped.report["flipped_for_pockets"] == true);
  CHECK(findLayerJson(resFlipped.report, "POCKET_2.5mm") != nullptr);
}

TEST_CASE("CncPlateExporter applies dogbone and T-bone corner reliefs selectively", "[cnc]")
{
  const fs::path tmpDir = makeTempTestDir("openscad_cnc_reliefs");
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  // 80 x 50 x 6 mm plate with a 20 x 10 mm rectangular pocket [10..30]x[20..30] (depth 3mm)
  // AND a Ø10mm circular through-hole centered at (55, 25).
  manifold::Manifold m = manifold::Manifold::Cube({80.0, 50.0, 6.0});
  m -= manifold::Manifold::Cube({20.0, 10.0, 4.0}).Translate({10.0, 20.0, 3.0});
  m -= manifold::Manifold::Cylinder(10.0, 5.0, 5.0, 32).Translate({55.0, 25.0, -2.0});
  const auto geom = std::make_shared<ManifoldGeometry>(m);

  // Requires tool_diameter_mm > 0 when corner_relief != "none"
  {
    CncPlateOptions badOpts;
    badOpts.corner_relief = "dogbone";
    badOpts.tool_diameter_mm = 0.0;
    const auto bad = exportSingleCncPlate(geom, "bad", tmpDir / "bad.dxf", badOpts);
    CHECK_FALSE(bad.ok);
  }

  // Dogbone relief with 3.175mm (1/8") endmill: only the 4 rectangle corners get reliefs, NOT the
  // circle!
  CncPlateOptions dogOpts;
  dogOpts.tool_diameter_mm = 3.175;
  dogOpts.corner_relief = "dogbone";
  dogOpts.relief_overcut_mm = 0.05;
  const auto resDog = exportSingleCncPlate(geom, "dog", tmpDir / "dog.dxf", dogOpts);
  REQUIRE(resDog.ok);
  CHECK(resDog.report["relief_count"] == 4);

  const DxfLayer *pDog = findDxfLayer(resDog.layers, "POCKET_3mm");
  REQUIRE(pDog != nullptr);
  CHECK(pointInPolygon2d(pDog->geometry, Vector2d(10.0, 20.0)));
  CHECK(pointInPolygon2d(pDog->geometry, Vector2d(30.0, 20.0)));
  CHECK(pointInPolygon2d(pDog->geometry, Vector2d(30.0, 30.0)));
  CHECK(pointInPolygon2d(pDog->geometry, Vector2d(10.0, 30.0)));

  // T-bone relief: stays within overcut on the longer 20mm Y walls, protrudes ~R_tool along shorter 10mm
  // X ends
  CncPlateOptions tboneOpts = dogOpts;
  tboneOpts.corner_relief = "tbone";
  const auto resTbone = exportSingleCncPlate(geom, "tbone", tmpDir / "tbone.dxf", tboneOpts);
  REQUIRE(resTbone.ok);
  CHECK(resTbone.report["relief_count"] == 4);

  const DxfLayer *pTbone = findDxfLayer(resTbone.layers, "POCKET_3mm");
  REQUIRE(pTbone != nullptr);
  const BoundingBox bbT = pTbone->geometry.getBoundingBox();
  CHECK(bbT.min().y() >= 20.0 - 0.1);
  CHECK(bbT.max().y() <= 30.0 + 0.1);
  CHECK(bbT.min().x() < 10.0 - 1.2);
  CHECK(bbT.max().x() > 30.0 + 1.2);
}

TEST_CASE("CncPlateExporter applies kerf compensation, inch units, and cutter/undercut warnings",
          "[cnc]")
{
  const fs::path tmpDir = makeTempTestDir("openscad_cnc_kerf_in");
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  // 1) Kerf compensation: 100 x 50 mm plate with Ø10 mm through hole, kerf = 0.4 mm -> +/-0.2 mm
  {
    manifold::Manifold m = manifold::Manifold::Cube({100.0, 50.0, 6.0});
    m -= manifold::Manifold::Cylinder(10.0, 5.0, 5.0, 64).Translate({50.0, 25.0, -2.0});
    CncPlateOptions opts;
    opts.kerf_mm = 0.4;
    const auto res =
      exportSingleCncPlate(std::make_shared<ManifoldGeometry>(m), "kerf", tmpDir / "kerf.dxf", opts);
    REQUIRE(res.ok);

    const DxfLayer *outL = findDxfLayer(res.layers, "OUTLINE");
    const DxfLayer *holeL = findDxfLayer(res.layers, "THROUGH_HOLES");
    REQUIRE(outL != nullptr);
    REQUIRE(holeL != nullptr);
    const BoundingBox outBb = outL->geometry.getBoundingBox();
    const BoundingBox holeBb = holeL->geometry.getBoundingBox();
    CHECK(outBb.sizes().x() == Catch::Approx(100.4).epsilon(1e-2));
    CHECK(outBb.sizes().y() == Catch::Approx(50.4).epsilon(1e-2));
    CHECK(holeBb.sizes().x() == Catch::Approx(9.6).epsilon(0.05));
    CHECK(holeBb.sizes().y() == Catch::Approx(9.6).epsilon(0.05));
  }

  // 2) Inches mode ($INSUNITS=1, scaled coords, POCKET_0.125in)
  {
    manifold::Manifold m = manifold::Manifold::Cube({101.6, 50.8, 6.35});
    m -= manifold::Manifold::Cube({25.4, 25.4, 4.0}).Translate({38.1, 12.7, 3.175});
    CncPlateOptions opts;
    opts.units = "in";
    const auto res =
      exportSingleCncPlate(std::make_shared<ManifoldGeometry>(m), "inches", tmpDir / "inches.dxf", opts);
    REQUIRE(res.ok);
    const std::string dxf = readFileString(tmpDir / "inches.dxf");
    CHECK_THAT(dxf, Catch::Matchers::ContainsSubstring("$INSUNITS\n 70\n1\n"));
    CHECK(findLayerJson(res.report, "POCKET_0.125in") != nullptr);
    const DxfLayer *outL = findDxfLayer(res.layers, "OUTLINE");
    REQUIRE(outL != nullptr);
    const BoundingBox outBb = outL->geometry.getBoundingBox();
    CHECK(outBb.sizes().x() == Catch::Approx(4.0).epsilon(1e-3));
    CHECK(outBb.sizes().y() == Catch::Approx(2.0).epsilon(1e-3));
  }

  // 3) Small hole warning, thickness mismatch warning, and 2-sided bottom pocket warning + BACK_POCKET_*
  {
    manifold::Manifold m = manifold::Manifold::Cube({80.0, 50.0, 10.0});
    m -= manifold::Manifold::Cylinder(14.0, 1.0, 1.0, 24).Translate({15.0, 25.0, -2.0});  // Ø2mm hole
    m -= manifold::Manifold::Cube({25.0, 25.0, 3.0})
           .Translate({40.0, 12.5, 8.0});  // top pocket (more area removed)
    m -= manifold::Manifold::Cube({10.0, 10.0, 2.5})
           .Translate({15.0, 5.0, -0.5});  // bottom pocket (2mm deep)
    CncPlateOptions opts;
    opts.tool_diameter_mm = 3.175;
    const auto res = exportSingleCncPlate(std::make_shared<ManifoldGeometry>(m), "warn",
                                          tmpDir / "warn.dxf", opts, 6.35);
    REQUIRE(res.ok);
    CHECK(findLayerJson(res.report, "BACK_POCKET_2mm") != nullptr);
    CHECK(res.report["warnings"].size() >= 3);
  }
}

#endif  // ENABLE_MANIFOLD
