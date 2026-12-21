#include <catch2/catch_all.hpp>
#include <filesystem>
#include <string>
#include <system_error>

#include "Feature.h"
#include "core/Builtins.h"
#include "core/McpServer.h"
#include "core/parsersettings.h"
#include "geometry/PartAnalyzer.h"
#include "glview/RenderSettings.h"
#include "json/json.hpp"
#include "platform/PlatformUtils.h"
#include "utils/scope_guard.hpp"

namespace fs = std::filesystem;

namespace {

void ensureFrcLibTestEnv()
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

nlohmann::json parseToolJson(const nlohmann::json& rpcResp)
{
  REQUIRE(rpcResp.contains("result"));
  REQUIRE(rpcResp["result"].contains("content"));
  REQUIRE(!rpcResp["result"]["content"].empty());
  return nlohmann::json::parse(rpcResp["result"]["content"][0]["text"].get<std::string>());
}

}  // namespace

TEST_CASE(
  "Bundled libraries/frc modules resolve automatically and generate manifold geometry, BOMs, and CNC "
  "DXFs",
  "[frc_lib][mcp]")
{
  ensureFrcLibTestEnv();

  const fs::path tmpDir = fs::temp_directory_path() / "openscad_frc_lib_test";
  fs::create_directories(tmpDir);
  const auto cleanup = sg::make_scope_guard([&] {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  McpSession session(tmpDir);
  if (!Feature::ExperimentalPart.is_enabled()) {
    CHECK(!Feature::ExperimentalPart.is_enabled());
    return;
  }

  // 1) Custom shooter plate using patterns & motor mount cutouts + COTS hardware + Rebels parts
  const std::string asmSrc =
    "include <frc/all.scad>\n"
    "part(\"Shooter Side Plate\", material = \"6061-Al\", process = \"cnc\", thickness = "
    "FRC_PLATE_1_8)\n"
    "  linear_extrude(height = FRC_PLATE_1_8, convexity = 10)\n"
    "    difference() {\n"
    "      frc_rounded_rect_2d(frc_in(10), frc_in(5), r = 6.35, center = true);\n"
    "      translate([-frc_in(3), 0]) frc_kraken_x60_mount_2d();\n"
    "      translate([frc_in(2), frc_in(1)]) frc_bearing_bore_2d();\n"
    "      translate([frc_in(2), -frc_in(1)]) frc_slot_2d(30, 8);\n"
    "      translate([-frc_in(0.5), 0]) frc_hex_bore_2d(0.5);\n"
    "    }\n"
    "translate([-frc_in(3), 0, 0]) frc_motor_kraken_x60();\n"
    "translate([frc_in(2), frc_in(1), 0]) reb_0001_bearing();\n"
    "translate([200, 0, 0]) frc_gusset_plate(\"90_corner\", thickness = 3.175);\n"
    "translate([0, 200, 0]) frc_box_tube(\"2x1\", length = frc_in(12), holes = true);\n"
    "translate([-250, 0, 0]) frc_roborio2();\n"
    "translate([-250, 180, 0]) frc_rev_pdh();\n"
    "translate([250, 200, 0]) frc_wheel(od_in = 4.0, width_in = 1.0);\n"
    "translate([250, 100, 0]) frc_htd5m_pulley(teeth = 24);\n"
    "translate([350, 0, 0]) frc_spur_gear_20dp(teeth = 36);\n"
    "translate([0, -150, 0]) frc_shcs_10_32(0.75);\n"
    "translate([20, -150, 0]) frc_nylock_10_32();\n"
    "translate([0, -250, 0]) frc_bumper_segment(length = frc_in(24), alliance = \"red\");\n";

  const auto val = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 1},
    {"method", "tools/call"},
    {"params", {{"name", "validate_scad"}, {"arguments", {{"source", asmSrc}}}}},
  }));
  CHECK(val["valid"] == true);
  CHECK(val["diagnostics"].empty());

  const auto insp = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 2},
    {"method", "tools/call"},
    {"params", {{"name", "inspect_geometry"}, {"arguments", {{"source", asmSrc}}}}},
  }));
  REQUIRE(insp["ok"] == true);
  CHECK(insp["metrics"]["is_manifold"] == true);
  CHECK(insp["metrics"]["volume_mm3"].get<double>() > 100000.0);

  const auto bom = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 3},
    {"method", "tools/call"},
    {"params", {{"name", "generate_bom"}, {"arguments", {{"source", asmSrc}}}}},
  }));
  REQUIRE(bom["ok"] == true);
  CHECK(bom["unique_parts"].get<size_t>() >= 12);
  // 568 g Kraken X60 + 295 g roboRIO + 555 g PDH + 210 g wheel + aluminum plates > 2000 g
  CHECK(bom["total_mass_g"].get<double>() > 2000.0);

  const auto interf = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 7},
    {"method", "tools/call"},
    {"params", {{"name", "check_interference"}, {"arguments", {{"source", asmSrc}}}}},
  }));
  REQUIRE(interf["ok"] == true);
  CHECK(interf["collision_free"] == true);
  CHECK(interf["collision_count"] == 0);

  // 2) Verify `use <frc/motors.scad>` without include + remaining motor/electronic modules
  const std::string useSrc =
    "use <frc/motors.scad>\n"
    "use <frc/electronics.scad>\n"
    "use <frc/fasteners.scad>\n"
    "frc_motor_kraken_x44();\n"
    "translate([80, 0, 0]) frc_motor_falcon_500();\n"
    "translate([160, 0, 0]) frc_motor_neo();\n"
    "translate([240, 0, 0]) frc_motor_neo_vortex();\n"
    "translate([320, 0, 0]) frc_motor_neo_550();\n"
    "translate([0, 120, 0]) frc_frc_battery();\n"
    "translate([220, 120, 0]) frc_spark_max();\n"
    "translate([300, 120, 0]) frc_spark_flex();\n"
    "translate([380, 120, 0]) frc_limelight();\n"
    "translate([480, 120, 0]) frc_limelight4();\n"
    "translate([580, 120, 0]) frc_pigeon2();\n"
    "translate([650, 120, 0]) frc_canivore();\n"
    "translate([0, -80, 0]) frc_bhcs_10_32();\n"
    "translate([20, -80, 0]) frc_shcs_1_4_20();\n"
    "translate([40, -80, 0]) frc_nylock_1_4_20();\n"
    "translate([60, -80, 0]) frc_blind_rivet();\n";

  const auto inspUse = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 4},
    {"method", "tools/call"},
    {"params", {{"name", "inspect_geometry"}, {"arguments", {{"source", useSrc}}}}},
  }));
  REQUIRE(inspUse["ok"] == true);
  CHECK(inspUse["metrics"]["is_manifold"] == true);
  CHECK(inspUse["diagnostics"].empty());

  // 3) Verify CNC plate DXF/SVG export from a bundled FRC gusset
  const fs::path dxfDir = tmpDir / "cnc";
  const auto cnc = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 5},
    {"method", "tools/call"},
    {"params",
     {{"name", "export_cnc_plates"},
      {"arguments",
       {{"source", "use <frc/tubing.scad>\nfrc_gusset_plate(\"T\");"},
        {"out_dir", dxfDir.generic_string()},
        {"export_svg", true}}}}},
  }));
  REQUIRE(cnc["ok"] == true);
  CHECK(cnc["count"] == 1);
  REQUIRE(cnc["plates"].is_array());
  CHECK(cnc["plates"].size() == 1);

  // 4) Batch B accuracy checks: REV PDH dims/mass, Kraken X44 mount, Flanged bearing flange, Box tube
  // process="stock", 45_angle gusset
  const std::string accSrc =
    "include <frc/all.scad>\n"
    "frc_rev_pdh();\n"
    "translate([300, 0, 0]) frc_battery();\n"
    "translate([0, 200, 0]) frc_flanged_hex_bearing();\n"
    "translate([100, 200, 0]) frc_box_tube(\"2x1\", length=100);\n"
    "translate([200, 200, 0]) frc_gusset_plate(\"45_angle\");\n"
    "translate([0, -200, 0]) linear_extrude(3) difference() { square([60, 60], center=true); "
    "frc_kraken_x44_mount_2d(); }\n"
    "translate([80, -200, 0]) linear_extrude(3) difference() { square([60, 60], center=true); "
    "frc_neo_mount_2d(); }\n"
    "translate([160, -200, 0]) linear_extrude(3) difference() { square([60, 60], center=true); "
    "frc_falcon_500_mount_2d(); }\n"
    "translate([240, -200, 0]) linear_extrude(3) difference() { square([60, 60], center=true); "
    "frc_neo_vortex_mount_2d(); }\n";
  const auto accBom = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 6},
    {"method", "tools/call"},
    {"params", {{"name", "generate_bom"}, {"arguments", {{"source", accSrc}}}}},
  }));
  REQUIRE(accBom["ok"] == true);
  bool foundPdh = false, foundTubeStock = false, foundBearing = false;
  for (const auto& item : accBom["items"]) {
    const std::string nm = item.value("part_name", "");
    if (nm == "REV PDH") {
      foundPdh = true;
      CHECK(item["unit_mass_g"].get<double>() == Catch::Approx(517.0));
    }
    if (nm.rfind("Box Tube", 0) == 0) {
      foundTubeStock = true;
      CHECK(item["process"] == "stock");
    }
    if (nm.find("Hex Bearing") != std::string::npos) {
      foundBearing = true;
    }
  }
  CHECK(foundPdh);
  CHECK(foundTubeStock);
  CHECK(foundBearing);

  for (const std::string matName : {"6063-T6", "4032-T6", "Acrylic (Medium-high impact)",
                                    "Polyethylene Cross-Linked", "Corrugated Paper", "Custom Plastic"}) {
    const auto info = lookupPartMaterial(matName);
    REQUIRE(info.has_value());
    CHECK(info->density_g_cm3 > 0.0);
  }

  // 5) ANSI #25 chain drive (15T -> 38T hunting-tooth ratio, exact 66-link loop) + motor bolts
  const std::string chainSrc =
    "include <frc/all.scad>\n"
    "t_drive = 15; t_driven = 38;\n"
    "c_dist = frc_chain_center_dist(t_drive, t_driven, 66);\n"
    "p_m = [-80, 0]; p_a = p_m + [c_dist, 0];\n"
    "z_c = FRC_PLATE_1_8 + 14.0;\n"
    "translate(p_m) frc_motor_kraken_x60();\n"
    "translate(p_m) frc_motor_bolts(plate_t = FRC_PLATE_1_8, length_in = 0.375);\n"
    "translate([p_m[0], p_m[1], z_c])\n"
    "  frc_sprocket_25(t_drive, bore_type = \"spline_xs\", hub_h = 5.0,\n"
    "    phase_deg = frc_chain_sprocket1_angle(p_m, t_drive, p_a, t_driven));\n"
    "translate([p_a[0], p_a[1], -10]) frc_hex_shaft(length = 50, nominal_in = 0.5);\n"
    "translate([p_a[0], p_a[1], z_c])\n"
    "  frc_sprocket_25(t_driven, bore_type = \"hex\", bore_in = 0.5,\n"
    "    phase_deg = frc_chain_sprocket2_angle(p_m, t_drive, p_a, t_driven));\n"
    "frc_roller_chain_25(p_m, t_drive, p_a, t_driven, z = z_c);\n";
  const auto chainInsp = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 8},
    {"method", "tools/call"},
    {"params", {{"name", "inspect_geometry"}, {"arguments", {{"source", chainSrc}}}}},
  }));
  REQUIRE(chainInsp["ok"] == true);
  CHECK(chainInsp["metrics"]["is_manifold"] == true);
  const auto chainInt = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 9},
    {"method", "tools/call"},
    {"params", {{"name", "check_interference"}, {"arguments", {{"source", chainSrc}}}}},
  }));
  REQUIRE(chainInt["ok"] == true);
  CHECK(chainInt["collision_free"] == true);
  CHECK(chainInt["collision_count"] == 0);

  // 6) Expanded COTS catalog: swerve modules, gearboxes, motors/servos, #35 chain, timing belt,
  // MAXSpline, bearings, compliant wheels, electronics/sensors, pneumatics, fasteners & REB presets
  const std::string cotsSrc =
    "include <frc/all.scad>\n"
    "frc_swerve_maxswerve_3in(wheel_angle_deg = 15);\n"
    "translate([240, 0, 0]) frc_swerve_sds_mk5n(variant = \"A\");\n"
    "translate([480, 0, 0]) frc_swerve_sds_mk5n(variant = \"B\");\n"
    "translate([720, 0, 0]) frc_swerve_sds_mk4i();\n"
    "translate([0, 220, 90]) frc_maxplanetary(stages = 2);\n"
    "translate([110, 220, 90]) frc_ultraplanetary(stages = 2);\n"
    "translate([220, 220, 90]) frc_planetary_x(stages = 2);\n"
    "translate([340, 220, 90]) frc_versaplanetary(stages = 2);\n"
    "translate([460, 220, 90]) frc_sport_gearbox(stages = 2);\n"
    "translate([0, 380, 120]) frc_motor_neo2();\n"
    "translate([100, 380, 120]) frc_motor_cim();\n"
    "translate([200, 380, 120]) frc_motor_minicim();\n"
    "translate([300, 380, 120]) frc_motor_775pro();\n"
    "translate([380, 380, 0]) frc_servo_standard(20);\n"
    "translate([460, 380, 0]) frc_servo_micro(-15);\n"
    "c35 = frc_chain_center_dist(15, 32, 58, pitch = 9.525);\n"
    "p35a = [0, 560]; p35b = [c35, 560];\n"
    "translate([p35a[0], p35a[1], 0]) frc_sprocket_35(15, bore_type = \"hex\",\n"
    "  phase_deg = frc_chain_sprocket1_angle(p35a, 15, p35b, 32, 9.525));\n"
    "translate([p35b[0], p35b[1], 0]) frc_sprocket_35(32, bore_type = \"hex\",\n"
    "  phase_deg = frc_chain_sprocket2_angle(p35a, 15, p35b, 32, 9.525));\n"
    "frc_roller_chain_35(p35a, 15, p35b, 32, z = 0);\n"
    "cb = frc_belt_center_dist(18, 36, 72, pitch_mm = 5.0);\n"
    "bp1 = [0, 740]; bp2 = [cb, 740];\n"
    "translate([bp1[0], bp1[1], 0]) frc_htd5m_pulley(18, width_mm = 15.0);\n"
    "translate([bp2[0], bp2[1], 0]) frc_htd5m_pulley(36, width_mm = 15.0);\n"
    "frc_timing_belt(bp1, 18, bp2, 36, pitch_mm = 5.0, width_mm = 15.0, z = 0);\n"
    "translate([320, 740, 0]) frc_compliant_wheel(4.0, 1.0, \"maxspline\", 0.5, 35);\n"
    "translate([460, 740, 0]) frc_maxspline_shaft(length = 80);\n"
    "translate([540, 740, 0]) frc_maxspline_collar();\n"
    "translate([660, 740, 0]) frc_vh109_radio();\n"
    "translate([810, 740, 0]) frc_main_breaker_120a();\n"
    "translate([910, 740, 20]) frc_rsl();\n"
    "translate([0, 920, 0]) frc_ctre_pdp2();\n"
    "translate([280, 920, 0]) frc_rev_ph();\n"
    "translate([440, 920, 0]) frc_ctre_pcm();\n"
    "translate([600, 920, 0]) frc_air_compressor();\n"
    "translate([820, 920, 0]) frc_pneumatic_cylinder(20, 100, extension = 0.5);\n"
    "translate([900, 920, 0]) frc_pancake_cylinder(extension = 0.5);\n"
    "translate([0, 1080, 0]) frc_rev_through_bore_encoder();\n"
    "translate([100, 1080, 0]) frc_cancoder();\n"
    "translate([180, 1080, 0]) frc_jetson_orin_nano();\n"
    "translate([320, 1080, 0]) reb_0015_sprocket_35(15);\n"
    "translate([420, 1080, 0]) reb_0018_bearing_retainer(true);\n";
  const auto cotsVal = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 10},
    {"method", "tools/call"},
    {"params", {{"name", "validate_scad"}, {"arguments", {{"source", cotsSrc}}}}},
  }));
  CHECK(cotsVal["valid"] == true);
  CHECK(cotsVal["diagnostics"].empty());
  const auto cotsInsp = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 11},
    {"method", "tools/call"},
    {"params", {{"name", "inspect_geometry"}, {"arguments", {{"source", cotsSrc}}}}},
  }));
  REQUIRE(cotsInsp["ok"] == true);
  CHECK(cotsInsp["metrics"]["is_manifold"] == true);
  CHECK(cotsInsp["metrics"]["degenerate_triangles"] == 0);
  const auto cotsInt = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 12},
    {"method", "tools/call"},
    {"params", {{"name", "check_interference"}, {"arguments", {{"source", cotsSrc}}}}},
  }));
  REQUIRE(cotsInt["ok"] == true);
  CHECK(cotsInt["collision_free"] == true);
  CHECK(cotsInt["collision_count"] == 0);
  const auto cotsBom = parseToolJson(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 13},
    {"method", "tools/call"},
    {"params", {{"name", "generate_bom"}, {"arguments", {{"source", cotsSrc}}}}},
  }));
  REQUIRE(cotsBom["ok"] == true);
  CHECK(cotsBom["unique_parts"].get<size_t>() >= 35);
  CHECK(cotsBom["total_mass_g"].get<double>() > 15000.0);
}
