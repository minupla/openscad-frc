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

#include <catch2/catch_all.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "core/AST.h"
#include "core/BuiltinContext.h"
#include "core/Builtins.h"
#include "core/CurveDiscretizer.h"
#include "core/EvaluationSession.h"
#include "core/RenderVariables.h"
#include "core/ScopeContext.h"
#include "core/SourceFile.h"
#include "core/Tree.h"
#include "core/parsersettings.h"
#include "geometry/GeometryEvaluator.h"
#include "geometry/GeometryInspector.h"
#include "geometry/PolySet.h"
#ifdef ENABLE_MANIFOLD
#include "geometry/manifold/ManifoldGeometry.h"
#include "geometry/manifold/manifoldutils.h"
#endif
#include "glview/RenderSettings.h"
#include "io/export.h"
#include "io/import_step.h"
#include "openscad.h"
#include "platform/PlatformUtils.h"
#include "utils/scope_guard.hpp"

namespace fs = std::filesystem;

#if defined(ENABLE_OCCT) && defined(ENABLE_MANIFOLD)

namespace {

void ensureOpenScadInitialized()
{
  static const bool initialized = []() {
    std::error_code ec;
    if (const auto cwd = fs::current_path(ec); ec || cwd.empty()) {
      fs::current_path(fs::temp_directory_path(), ec);
    }
    const auto testsDir = fs::path(OPENSCAD_TEST_DATA_DIR).parent_path();
    PlatformUtils::registerApplicationPath(testsDir.generic_string());
    Builtins::initialize();
    parser_init();
    RenderSettings::inst()->backend3D = RenderBackend3D::ManifoldBackend;
    return true;
  }();
  (void)initialized;
}

std::shared_ptr<const Geometry> evalScad(const std::string& code, const fs::path& docDir)
{
  ensureOpenScadInitialized();
  std::error_code ec;
  fs::path prevCwd = fs::current_path(ec);
  if (ec || prevCwd.empty()) prevCwd = fs::temp_directory_path();
  fs::current_path(docDir, ec);
  auto restoreCwd = sg::make_scope_guard([prevCwd]() {
    std::error_code rec;
    fs::current_path(prevCwd, rec);
  });

  SourceFile *root = nullptr;
  const std::string fname = (docDir / "test.scad").generic_string();
  REQUIRE(parse(root, code, fname, fname, false));
  std::unique_ptr<SourceFile> rootGuard(root);
  root->handleDependencies(false);

  EvaluationSession session{docDir.generic_string()};
  ContextHandle<BuiltinContext> ctx{Context::create<BuiltinContext>(&session)};
  RenderVariables renderVars;
  renderVars.preview = false;
  renderVars.time = 0.0;
  renderVars.applyToContext(ctx);

  AbstractNode::resetIndexCounter();
  std::shared_ptr<const FileContext> fileContext;
  auto rootNode = root->instantiate(*ctx, &fileContext);
  REQUIRE(rootNode != nullptr);

  Tree tree(rootNode, docDir.generic_string());
  GeometryEvaluator geomeval(tree);
  auto geom = geomeval.evaluateGeometry(*tree.root(), true);
  REQUIRE(geom != nullptr);
  return geom;
}

}  // namespace

TEST_CASE("STEP export/import round-trip preserves dimensions, manifoldness, and planar faces",
          "[io][step]")
{
  const fs::path tmpDir = fs::temp_directory_path() / "openscad_step_roundtrip_test";
  fs::create_directories(tmpDir);
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });
  const fs::path stepPath = tmpDir / "gusset.step";

  const std::string scad =
    "difference() {\n"
    "  cube([40, 30, 6]);\n"
    "  translate([10, 15, -1]) cylinder(d=5, h=8, $fn=24);\n"
    "  translate([30, 15, -1]) cylinder(d=5, h=8, $fn=24);\n"
    "}\n";
  const auto origGeom = evalScad(scad, tmpDir);
  const auto origMani = ManifoldUtils::createManifoldFromGeometry(origGeom);
  REQUIRE(origMani != nullptr);
  const double origVol = origMani->getManifold().Volume();
  REQUIRE(origVol ==
          Catch::Approx(40.0 * 30.0 * 6.0 - 2.0 * 3.14159265358979 * 2.5 * 2.5 * 6.0).epsilon(0.02));

  Camera cam;
  CmdLineExportOptions opts;
  ExportInfo info =
    createExportInfo(FileFormat::STEP, fileformat::info(FileFormat::STEP), "gusset.scad", &cam, opts);
  REQUIRE(exportFileByName(origGeom, stepPath.generic_string(), info));
  REQUIRE(fs::exists(stepPath));

  // Verify STEP output contains unified planar faces (ADVANCED_FACE / PLANE).
  std::string stepContent;
  {
    std::ifstream ifs(stepPath);
    stepContent.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  }
  CHECK(stepContent.find("ISO-10303-21") != std::string::npos);
  CHECK(stepContent.find("PLANE(") != std::string::npos);
  CHECK(stepContent.find("MANIFOLD_SOLID_BREP") != std::string::npos);

  const std::string importScad = "import(\"" + stepPath.generic_string() + "\");\n";
  const auto reGeom = evalScad(importScad, tmpDir);
  const auto metrics = inspectGeometry(reGeom);
  CHECK(metrics["is_manifold"] == true);
  CHECK(metrics["bbox"]["size"][0].get<double>() == Catch::Approx(40.0).margin(0.05));
  CHECK(metrics["bbox"]["size"][1].get<double>() == Catch::Approx(30.0).margin(0.05));
  CHECK(metrics["bbox"]["size"][2].get<double>() == Catch::Approx(6.0).margin(0.05));
  CHECK(metrics["volume_mm3"].get<double>() == Catch::Approx(origVol).epsilon(0.005));
}

TEST_CASE("STEP importer automatically converts INCH source units to millimeters", "[io][step]")
{
  const fs::path tmpDir = fs::temp_directory_path() / "openscad_step_inch_test";
  fs::create_directories(tmpDir);
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });
  const fs::path mmStep = tmpDir / "unit_box_mm.step";
  const fs::path inchStep = tmpDir / "unit_box_inch.step";

  const auto boxGeom = evalScad("cube([1, 1, 1]);\n", tmpDir);
  Camera cam;
  CmdLineExportOptions opts;
  ExportInfo info =
    createExportInfo(FileFormat::STEP, fileformat::info(FileFormat::STEP), "unit_box.scad", &cam, opts);
  REQUIRE(exportFileByName(boxGeom, mmStep.generic_string(), info));

  std::string txt;
  {
    std::ifstream ifs(mmStep);
    txt.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
  }
  const std::string mmUnitToken = "( LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(.MILLI.,.METRE.) )";
  const size_t pos = txt.find(mmUnitToken);
  REQUIRE(pos != std::string::npos);
  const std::string inchUnitToken =
    "( CONVERSION_BASED_UNIT('INCH',#9901) LENGTH_UNIT() NAMED_UNIT(#9900) )";
  txt.replace(pos, mmUnitToken.size(), inchUnitToken);
  const size_t endsec = txt.rfind("ENDSEC;");
  REQUIRE(endsec != std::string::npos);
  const std::string inchDefs =
    "#9900=DIMENSIONAL_EXPONENTS(1.,0.,0.,0.,0.,0.,0.);\n"
    "#9901=LENGTH_MEASURE_WITH_UNIT(LENGTH_MEASURE(25.4),#9902);\n"
    "#9902=(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.));\n";
  txt.insert(endsec, inchDefs);

  {
    std::ofstream ofs(inchStep, std::ios::binary);
    ofs.write(txt.data(), static_cast<std::streamsize>(txt.size()));
  }

  auto ps = import_step(inchStep.generic_string(), CurveDiscretizer(12), boost::none, Location::NONE);
  REQUIRE(ps != nullptr);
  const auto bb = ps->getBoundingBox();
  CHECK(bb.sizes().x() == Catch::Approx(25.4).margin(0.05));
  CHECK(bb.sizes().y() == Catch::Approx(25.4).margin(0.05));
  CHECK(bb.sizes().z() == Catch::Approx(25.4).margin(0.05));
}

#endif  // defined(ENABLE_OCCT) && defined(ENABLE_MANIFOLD)
