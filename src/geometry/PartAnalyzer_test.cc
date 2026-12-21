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

#include "geometry/PartAnalyzer.h"

#include <catch2/catch_all.hpp>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <system_error>

#include "Feature.h"
#include "core/Builtins.h"
#include "core/McpServer.h"
#include "core/parsersettings.h"
#include "glview/RenderSettings.h"
#include "json/json.hpp"
#include "platform/PlatformUtils.h"
#include "utils/scope_guard.hpp"

namespace fs = std::filesystem;

namespace {

void ensurePartTestEnv()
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
}

nlohmann::json callMcpTool(McpSession& session, int id, const std::string& name,
                           const nlohmann::json& args)
{
  const auto resp = session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", id},
    {"method", "tools/call"},
    {"params", {{"name", name}, {"arguments", args}}},
  });
  REQUIRE(resp.contains("result"));
  REQUIRE(resp["result"].contains("content"));
  return nlohmann::json::parse(resp["result"]["content"][0]["text"].get<std::string>());
}

std::string toUtf16LeWithBom(const std::string& ascii)
{
  std::string out;
  out.reserve(2 + ascii.size() * 2);
  out.push_back(static_cast<char>(0xFF));
  out.push_back(static_cast<char>(0xFE));
  for (const unsigned char ch : ascii) {
    out.push_back(static_cast<char>(ch));
    out.push_back('\0');
  }
  return out;
}

}  // namespace

TEST_CASE("Material table and XML .sldmat loader resolve materials", "[geometry]")
{
  const auto al = lookupPartMaterial("6061-T6");
  REQUIRE(al.has_value());
  CHECK(al->canonical_name == "6061-Al");
  CHECK(al->density_g_cm3 == Catch::Approx(2.70));

  const auto lexan = lookupPartMaterial("Lexan");
  REQUIRE(lexan.has_value());
  CHECK(lexan->canonical_name == "polycarbonate");
  CHECK(lexan->density_g_cm3 == Catch::Approx(1.20));

  const auto coro = lookupPartMaterial("Coroplast");
  REQUIRE(coro.has_value());
  CHECK(coro->density_g_cm3 == Catch::Approx(0.30));

  const auto uhmw = lookupPartMaterial("UHMW");
  const auto hdpe = lookupPartMaterial("HDPE");
  REQUIRE(uhmw.has_value());
  REQUIRE(hdpe.has_value());
  CHECK(uhmw->density_g_cm3 == Catch::Approx(0.94));
  CHECK(hdpe->density_g_cm3 == Catch::Approx(0.97));

  const auto petg30 = lookupPartMaterial("30% FILL PETG");
  REQUIRE(petg30.has_value());
  CHECK(petg30->density_g_cm3 == Catch::Approx(0.485));

  const auto nylon75 = lookupPartMaterial("75%  FILL NYLON");
  REQUIRE(nylon75.has_value());
  CHECK(nylon75->density_g_cm3 == Catch::Approx(0.865));

  const fs::path tmpDir =
    fs::temp_directory_path() / ("openscad-sldmat-test-" + std::to_string(std::random_device{}()));
  fs::create_directories(tmpDir);
  auto cleanup = sg::make_scope_guard([&]() {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  const fs::path sldPath = tmpDir / "test_materials.sldmat";
  const std::string xml =
    "<?xml version=\"1.0\" encoding=\"UTF-16\"?>\n"
    "<mstns:materials>\n"
    "  <classification name=\"CUSTOM ALLOYS\">\n"
    "    <material name=\"TEST CARBON TUBE\">\n"
    "      <physicalproperties><DENS value=\"1550\"/></physicalproperties>\n"
    "    </material>\n"
    "  </classification>\n"
    "</mstns:materials>\n";
  {
    std::ofstream ofs(sldPath, std::ios::binary);
    const std::string utf16 = toUtf16LeWithBom(xml);
    ofs.write(utf16.data(), static_cast<std::streamsize>(utf16.size()));
  }

  size_t loaded = 0;
  std::string err;
  REQUIRE(loadSldmatMaterials(sldPath, loaded, err));
  CHECK(loaded == 1);
  const auto custom = lookupPartMaterial("test carbon tube");
  REQUIRE(custom.has_value());
  CHECK(custom->density_g_cm3 == Catch::Approx(1.55));
  CHECK(custom->category == "CUSTOM ALLOYS");
}

TEST_CASE("generate_bom groups repeated parts, handles infill and COTS overrides, and computes CoG",
          "[geometry][mcp]")
{
  ensurePartTestEnv();

  const fs::path tmpDir =
    fs::temp_directory_path() / ("openscad-bom-test-" + std::to_string(std::random_device{}()));
  fs::create_directories(tmpDir);
  auto cleanup = sg::make_scope_guard([&]() {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  const std::string src = R"SCAD(
    part("intake") {
      translate([0, 0, 0])
        part("side_plate", material="6061-Al", process="cnc", thickness=3.175, color="silver")
          cube([10, 10, 10]); // 1 cm^3 -> 2.70 g, center (5, 5, 5)
      translate([100, 0, 0])
        part("side_plate", material="6061-Al", process="cnc", thickness=3.175, color="silver")
          cube([10, 10, 10]); // 1 cm^3 -> 2.70 g, center (105, 5, 5)
      translate([0, 50, 0])
        part("roller", material="PLA", process="3dp", infill=25)
          cube([20, 20, 20]); // 8 cm^3 solid = 9.92 g; 25% infill < solid
      translate([0, 0, 50])
        part("roller_pct", material="PLA", process="3dp", infill=0.25)
          cube([20, 20, 20]);
      translate([50, 0, 0])
        part("stepper", process="cots", mass_g=280, vendor="OMC")
          cube([10, 10, 10]); // center (55, 5, 5), mass 576 g
    }
  )SCAD";

  McpSession session(tmpDir);
  if (!Feature::ExperimentalPart.is_enabled()) {
    CHECK(!Feature::ExperimentalPart.is_enabled());
    return;
  }
  const fs::path csvPath = tmpDir / "bom.csv";
  const fs::path mdPath = tmpDir / "bom.md";

  const auto bom = callMcpTool(session, 1, "generate_bom",
                               {
                                 {"source", src},
                                 {"weight_limit_lb", 5.0},
                                 {"output_csv", csvPath.generic_string()},
                                 {"output_markdown", mdPath.generic_string()},
                               });
  REQUIRE(bom["ok"] == true);
  CHECK(bom["total_instances"] == 5);
  CHECK(bom["unique_parts"] == 4);  // outer part("intake") wrapper is NOT double-counted
  CHECK(bom["within_weight_limit"] == true);
  CHECK(fs::exists(csvPath));
  CHECK(fs::exists(mdPath));
  CHECK_THAT(bom["csv"].get<std::string>(), Catch::Matchers::ContainsSubstring("side_plate,2,6061-Al"));
  CHECK_THAT(bom["markdown"].get<std::string>(), Catch::Matchers::ContainsSubstring("| stepper | 1 |"));

  double rollerMass = 0.0;
  double rollerPctMass = 0.0;
  double sidePlateTotalMass = 0.0;
  for (const auto& item : bom["items"]) {
    const std::string name = item["part_name"];
    if (name == "side_plate") {
      CHECK(item["quantity"] == 2);
      sidePlateTotalMass = item["total_mass_g"].get<double>();
      REQUIRE(!item["assembly_paths"].empty());
      CHECK(item["assembly_paths"][0] == "intake");
    } else if (name == "roller") {
      rollerMass = item["unit_mass_g"].get<double>();
    } else if (name == "roller_pct") {
      rollerPctMass = item["unit_mass_g"].get<double>();
    } else if (name == "stepper") {
      CHECK(item["unit_mass_g"] == Catch::Approx(280.0).epsilon(1e-6));
    }
  }
  CHECK(sidePlateTotalMass == Catch::Approx(5.40).epsilon(1e-5));
  CHECK(rollerMass > 0.0);
  CHECK(rollerMass < 8.0 * 1.24);
  CHECK(rollerMass == Catch::Approx(rollerPctMass).epsilon(1e-6));

  // Analytical composite CoG check across the 5 parts
  const double m1 = 2.70;
  const double m2 = 2.70;
  const double m3 = rollerMass;
  const double m4 = rollerPctMass;
  const double m5 = 280.0;
  const double totalM = m1 + m2 + m3 + m4 + m5;
  const double expectedCogX = (m1 * 5.0 + m2 * 105.0 + m3 * 10.0 + m4 * 10.0 + m5 * 55.0) / totalM;
  const double expectedCogY = (m1 * 5.0 + m2 * 5.0 + m3 * 60.0 + m4 * 10.0 + m5 * 5.0) / totalM;
  const double expectedCogZ = (m1 * 5.0 + m2 * 5.0 + m3 * 10.0 + m4 * 60.0 + m5 * 5.0) / totalM;
  CHECK(bom["total_mass_g"] == Catch::Approx(totalM).epsilon(1e-5));
  CHECK(bom["center_of_gravity_mm"][0] == Catch::Approx(expectedCogX).margin(1e-4));
  CHECK(bom["center_of_gravity_mm"][1] == Catch::Approx(expectedCogY).margin(1e-4));
  CHECK(bom["center_of_gravity_mm"][2] == Catch::Approx(expectedCogZ).margin(1e-4));
}

TEST_CASE("check_interference detects overlaps, ignores touching faces, and checks clearance",
          "[geometry][mcp]")
{
  ensurePartTestEnv();
  McpSession session(fs::temp_directory_path());
  if (!Feature::ExperimentalPart.is_enabled()) {
    CHECK(!Feature::ExperimentalPart.is_enabled());
    return;
  }

  // 1. Touching faces: [0..10] and [10..20] -> 0 collisions
  const std::string touchingSrc = R"SCAD(
    part("left") cube([10, 10, 10]);
    translate([10, 0, 0]) part("right") cube([10, 10, 10]);
  )SCAD";
  const auto touchRes = callMcpTool(session, 1, "check_interference", {{"source", touchingSrc}});
  REQUIRE(touchRes["ok"] == true);
  CHECK(touchRes["collision_free"] == true);
  CHECK(touchRes["collision_count"] == 0);

  // 2. Overlapping parts: [0..12] and [10..20] -> 2x10x10 = 200 mm^3 overlap
  // Plus a third ghost part marked exclude_from_collision=true and a % background part
  const std::string overlapSrc = R"SCAD(
    part("plate_a") cube([12, 10, 10]);
    translate([10, 0, 0]) part("plate_b") cube([10, 10, 10]);
    part("ignored_part", exclude_from_collision=true) cube([5, 5, 5]);
    %part("bg_part") cube([5, 5, 5]);
  )SCAD";
  const auto ovRes = callMcpTool(session, 2, "check_interference", {{"source", overlapSrc}});
  REQUIRE(ovRes["ok"] == true);
  CHECK(ovRes["collision_free"] == false);
  CHECK(ovRes["checked_parts"] == 2);
  REQUIRE(ovRes["collision_count"] == 1);
  CHECK(ovRes["collisions"][0]["overlap_volume_mm3"] == Catch::Approx(200.0).epsilon(1e-4));

  // 3. Clearance check: 1.0 mm gap passes at 0.5 mm, fails at 2.0 mm
  const std::string gapSrc = R"SCAD(
    part("p1") cube([10, 10, 10]);
    translate([11, 0, 0]) part("p2") cube([10, 10, 10]);
  )SCAD";
  const auto okGap =
    callMcpTool(session, 3, "check_interference", {{"source", gapSrc}, {"clearance_mm", 0.5}});
  CHECK(okGap["collision_free"] == true);
  CHECK(okGap["clearance_violation_count"] == 0);

  const auto badGap =
    callMcpTool(session, 4, "check_interference", {{"source", gapSrc}, {"clearance_mm", 2.0}});
  CHECK(badGap["collision_free"] == false);
  REQUIRE(badGap["clearance_violation_count"] == 1);
  CHECK(badGap["clearance_violations"][0]["min_distance_mm"] == Catch::Approx(1.0).margin(1e-4));
}

TEST_CASE("check_frame_perimeter and export_parts work on multi-part assemblies", "[geometry][mcp]")
{
  ensurePartTestEnv();

  const fs::path tmpDir =
    fs::temp_directory_path() / ("openscad-frame-test-" + std::to_string(std::random_device{}()));
  fs::create_directories(tmpDir);
  auto cleanup = sg::make_scope_guard([&]() {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  McpSession session(tmpDir);
  if (!Feature::ExperimentalPart.is_enabled()) {
    CHECK(!Feature::ExperimentalPart.is_enabled());
    return;
  }

  // 28" = 711.2 mm -> centered [-355.6, +355.6]
  const std::string okChassis = R"SCAD(
    translate([-300, -300, 0])
      part("chassis") cube([600, 600, 100]);
  )SCAD";
  const auto frameOk =
    callMcpTool(session, 1, "check_frame_perimeter",
                {{"source", okChassis}, {"frame_size_in", {28, 28}}, {"max_height_in", 48}});
  CHECK(frameOk["ok"] == true);
  CHECK(frameOk["compliant"] == true);
  CHECK(frameOk["within_frame"] == true);
  CHECK(frameOk["above_ground"] == true);
  CHECK(frameOk["violations"].empty());

  const std::string violatingChassis = R"SCAD(
    translate([-300, -300, 0])
      part("chassis") cube([600, 600, 100]);
    translate([355.6, -25, -5])
      part("arm_tip") cube([200, 50, 50]); // extends 200mm past +X frame and 5mm below Z=0
  )SCAD";
  const auto frameBad = callMcpTool(session, 2, "check_frame_perimeter",
                                    {{"source", violatingChassis},
                                     {"frame_size_in", {28, 28}},
                                     {"max_extension_in", 4.0},
                                     {"min_z_mm", 0.0}});
  CHECK(frameBad["ok"] == true);
  CHECK(frameBad["compliant"] == false);
  CHECK(frameBad["within_frame"] == false);
  CHECK(frameBad["within_extension"] == false);
  CHECK(frameBad["above_ground"] == false);
  REQUIRE(frameBad["violations"].size() == 1);
  CHECK(frameBad["violations"][0]["part_name"] == "arm_tip");

  // export_parts in local vs world space
  const std::string rotatedSrc = R"SCAD(
    translate([100, 0, 0])
      rotate([0, 0, 90])
        part("bracket", process="3dp") cube([30, 10, 5]);
  )SCAD";
  const fs::path localDir = tmpDir / "local";
  const fs::path worldDir = tmpDir / "world";

  const auto expLocal =
    callMcpTool(session, 3, "export_parts",
                {{"source", rotatedSrc}, {"out_dir", localDir.generic_string()}, {"space", "local"}});
  REQUIRE(expLocal["ok"] == true);
  REQUIRE(expLocal["count"] == 1);
  CHECK(expLocal["exports"][0]["metrics"]["bbox"]["size"][0] == Catch::Approx(30.0).margin(1e-4));
  CHECK(expLocal["exports"][0]["metrics"]["bbox"]["size"][1] == Catch::Approx(10.0).margin(1e-4));
  CHECK(fs::exists(localDir / "bracket.stl"));

  const auto expWorld =
    callMcpTool(session, 4, "export_parts",
                {{"source", rotatedSrc}, {"out_dir", worldDir.generic_string()}, {"space", "world"}});
  REQUIRE(expWorld["ok"] == true);
  REQUIRE(expWorld["count"] == 1);
  // Rotated 90 deg around Z: X size becomes 10, Y size becomes 30, translated to X=[90,100]
  CHECK(expWorld["exports"][0]["metrics"]["bbox"]["size"][0] == Catch::Approx(10.0).margin(1e-4));
  CHECK(expWorld["exports"][0]["metrics"]["bbox"]["size"][1] == Catch::Approx(30.0).margin(1e-4));
  CHECK(fs::exists(worldDir / "bracket.stl"));
}

TEST_CASE(
  "Experimental 'part' feature toggles fallback shim vs native PartNode and preserves child color()",
  "[geometry][part]")
{
  ensurePartTestEnv();
  const fs::path tmpDir =
    fs::temp_directory_path() / ("openscad-part-feature-" + std::to_string(std::random_device{}()));
  fs::create_directories(tmpDir);
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  const std::string shimSrc =
    "module part(name=\"\", material=\"\", color=undef) {\n"
    "  if (color != undef) color(color) children(); else children();\n"
    "}\n"
    "part(\"plate\", material=\"6061-Al\", color=[1, 0, 0, 1]) color([0, 1, 0, 1]) cube([10, 10, 5]);\n";

  // 1) Disabled: fallback user module part() runs cleanly -> zero extracted PartNodes
  McpSession session(tmpDir);  // Note: McpSession enables part when EXPERIMENTAL=ON
  Feature::enable_feature("part", false);
  const auto bomOff = callMcpTool(session, 1, "generate_bom", {{"source", shimSrc}});
  REQUIRE(bomOff["ok"] == true);
  CHECK(bomOff["unique_parts"] == 0);

  // 2) Enabled: native PartNode overrides passthrough shim -> 1 extracted PartNode
  session.clearCache();
  Feature::enable_feature("part", true);
  if (!Feature::ExperimentalPart.is_enabled()) {
    CHECK(!Feature::ExperimentalPart.is_enabled());
    return;
  }
  const auto bomOn = callMcpTool(session, 2, "generate_bom", {{"source", shimSrc}});
  REQUIRE(bomOn["ok"] == true);
  CHECK(bomOn["unique_parts"] == 1);
  CHECK(bomOn["items"][0]["material"] == "6061-Al");
}
