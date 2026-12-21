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

#include "Feature.h"
#include "core/McpServer.h"

#include <Eigen/Core>
#include <catch2/catch_all.hpp>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <system_error>

#include "core/Builtins.h"
#include "core/parsersettings.h"
#include "geometry/Geometry.h"
#include "geometry/GeometryInspector.h"
#include "geometry/PolySet.h"
#include "geometry/PolySetBuilder.h"
#include "geometry/Polygon2d.h"
#include "glview/RenderSettings.h"
#include "json/json.hpp"
#include "platform/PlatformUtils.h"
#include "utils/scope_guard.hpp"

namespace fs = std::filesystem;

namespace {

void ensureOpenScadTestEnv()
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

std::shared_ptr<PolySet> makeBoxPolySet(double dx, double dy, double dz, double ox = 0.0,
                                        double oy = 0.0, double oz = 0.0)
{
  PolySetBuilder builder;
  const int v0 = builder.vertexIndex(Vector3d(ox, oy, oz));
  const int v1 = builder.vertexIndex(Vector3d(ox + dx, oy, oz));
  const int v2 = builder.vertexIndex(Vector3d(ox + dx, oy + dy, oz));
  const int v3 = builder.vertexIndex(Vector3d(ox, oy + dy, oz));
  const int v4 = builder.vertexIndex(Vector3d(ox, oy, oz + dz));
  const int v5 = builder.vertexIndex(Vector3d(ox + dx, oy, oz + dz));
  const int v6 = builder.vertexIndex(Vector3d(ox + dx, oy + dy, oz + dz));
  const int v7 = builder.vertexIndex(Vector3d(ox, oy + dy, oz + dz));

  // Bottom & Top
  builder.appendPolygon({v0, v3, v2, v1});
  builder.appendPolygon({v4, v5, v6, v7});
  // Sides
  builder.appendPolygon({v0, v1, v5, v4});
  builder.appendPolygon({v1, v2, v6, v5});
  builder.appendPolygon({v2, v3, v7, v6});
  builder.appendPolygon({v3, v0, v4, v7});

  auto ps = builder.build();
  ps->setConvexity(1);
  return std::shared_ptr<PolySet>(std::move(ps));
}

nlohmann::json parseToolText(const nlohmann::json& rpcResp)
{
  REQUIRE(rpcResp.contains("result"));
  REQUIRE(rpcResp["result"].contains("content"));
  REQUIRE(rpcResp["result"]["content"].is_array());
  REQUIRE(!rpcResp["result"]["content"].empty());
  return nlohmann::json::parse(rpcResp["result"]["content"][0]["text"].get<std::string>());
}

}  // namespace

TEST_CASE("jsonParamsToScadAssignments formats valid params and rejects invalid input", "[core][mcp]")
{
  const nlohmann::json params = {
    {"width", 42},
    {"ratio", 0.125},
    {"enabled", true},
    {"missing", nullptr},
    {"label", "CAD \"254\"\nLine\\2"},
    {"dims", {1, 2.5, "ok"}},
  };

  const std::string scad = jsonParamsToScadAssignments(params);
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("width = 42;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("ratio = 0.125;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("enabled = true;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("missing = undef;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("label = \"CAD \\\"254\\\"\\nLine\\\\2\";"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("dims = [1, 2.5, \"ok\"];"));

  CHECK(jsonParamsToScadAssignments(nlohmann::json(nullptr)).empty());
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json::array({1, 2})), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"1bad", 5}}), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"bad-key", 5}}), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"nested", {{"a", 1}}}}),
                  std::invalid_argument);
}

TEST_CASE("inspectGeometry computes 3D metrics, CoG, grounding, components, and 2D metrics",
          "[geometry][mcp]")
{
  ensureOpenScadTestEnv();

  SECTION("grounded 10x20x30 box")
  {
    const auto box = makeBoxPolySet(10.0, 20.0, 30.0);
    const auto m = inspectGeometry(box);
    CHECK(m["empty"] == false);
    CHECK(m["dimension"] == 3);
    CHECK(m["grounded"] == true);
    CHECK(m["z_min"] == Catch::Approx(0.0).margin(1e-6));
    CHECK(m["is_manifold"] == true);
    CHECK(m["volume_mm3"] == Catch::Approx(6000.0).epsilon(1e-6));
    CHECK(m["surface_area_mm2"] == Catch::Approx(2200.0).epsilon(1e-6));
    CHECK(m["component_count"] == 1);
    CHECK(m["center_of_gravity"][0] == Catch::Approx(5.0).margin(1e-6));
    CHECK(m["center_of_gravity"][1] == Catch::Approx(10.0).margin(1e-6));
    CHECK(m["center_of_gravity"][2] == Catch::Approx(15.0).margin(1e-6));
    CHECK(m["bbox"]["min"][0] == Catch::Approx(0.0).margin(1e-6));
    CHECK(m["bbox"]["max"][2] == Catch::Approx(30.0).margin(1e-6));
  }

  SECTION("floating box reports grounded == false")
  {
    const auto box = makeBoxPolySet(10.0, 10.0, 10.0, 0.0, 0.0, 5.0);
    const auto m = inspectGeometry(box);
    CHECK(m["grounded"] == false);
    CHECK(m["z_min"] == Catch::Approx(5.0).margin(1e-6));
  }

  SECTION("disjoint components count == 2")
  {
    Geometry::Geometries items;
    items.emplace_back(nullptr, makeBoxPolySet(5.0, 5.0, 5.0, 0.0, 0.0, 0.0));
    items.emplace_back(nullptr, makeBoxPolySet(5.0, 5.0, 5.0, 20.0, 0.0, 0.0));
    const auto list = std::make_shared<GeometryList>(items);
    const auto m = inspectGeometry(list);
    CHECK(m["component_count"] == 2);
    CHECK(m["volume_mm3"] == Catch::Approx(250.0).epsilon(1e-6));
  }

  SECTION("2D polygon metrics")
  {
    Outline2d rect;
    rect.vertices = {{0, 0}, {10, 0}, {10, 20}, {0, 20}};
    auto poly = std::make_shared<Polygon2d>(rect);
    const auto m = inspectGeometry(poly);
    CHECK(m["empty"] == false);
    CHECK(m["dimension"] == 2);
    CHECK(m["outlines"] == 1);
    CHECK(m["area_mm2"] == Catch::Approx(200.0).epsilon(1e-6));
  }
}

TEST_CASE("applySectionCut trims 3D geometry along plane", "[geometry][mcp]")
{
  ensureOpenScadTestEnv();
  const auto box = makeBoxPolySet(10.0, 20.0, 30.0);
  // Keep z <= 15 => normal (0, 0, -1), offset -15
  const auto cut = applySectionCut(box, Eigen::Vector3d(0.0, 0.0, -1.0), -15.0);
  REQUIRE(cut != nullptr);
  const auto m = inspectGeometry(cut);
  CHECK(m["volume_mm3"] == Catch::Approx(3000.0).epsilon(1e-5));
  CHECK(m["bbox"]["max"][2] == Catch::Approx(15.0).margin(1e-5));
}

TEST_CASE("McpSession handles JSON-RPC tools, caching, diagnostics, params, and batch export",
          "[core][mcp]")
{
  ensureOpenScadTestEnv();

  const fs::path tmpDir =
    fs::temp_directory_path() / ("openscad-mcp-test-" + std::to_string(std::random_device{}()));
  fs::create_directories(tmpDir);
  auto cleanup = sg::make_scope_guard([&]() {
    std::error_code ec;
    fs::remove_all(tmpDir, ec);
  });

  McpSession session(tmpDir);

  // 1. initialize & tools/list
  const auto initResp = session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 1},
    {"method", "initialize"},
    {"params", nlohmann::json::object()},
  });
  CHECK(initResp["result"]["serverInfo"]["name"] == "openscad");
  CHECK(initResp["result"]["protocolVersion"] == "2024-11-05");
  REQUIRE(initResp["result"].contains("instructions"));
  CHECK(initResp["result"]["instructions"].is_string());
  CHECK(!initResp["result"]["instructions"].get<std::string>().empty());

  const auto init2025 = session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 101},
    {"method", "initialize"},
    {"params", {{"protocolVersion", "2025-03-26"}}},
  });
  CHECK(init2025["result"]["protocolVersion"] == "2025-03-26");

  const auto notifResp = session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"method", "notifications/initialized"},
  });
  CHECK(notifResp.is_null());

  const auto listResp = session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 2},
    {"method", "tools/list"},
  });
  REQUIRE(listResp["result"]["tools"].size() == 12);

  // 2. inspect_geometry cache miss -> hit -> clear_cache -> miss
  const fs::path modelPath = tmpDir / "bracket.scad";
  {
    std::ofstream ofs(modelPath);
    ofs << "// [Dimensions]\n"
           "w = 10; // [5:50]\n"
           "h = 20;\n"
           "echo(w=w);\n"
           "cube([w, h, 30]);\n";
  }

  const nlohmann::json inspectReq = {
    {"jsonrpc", "2.0"},
    {"id", 3},
    {"method", "tools/call"},
    {"params",
     {{"name", "inspect_geometry"},
      {"arguments", {{"file", modelPath.generic_string()}, {"params", {{"w", 10}}}}}}},
  };
  const auto insp1 = parseToolText(session.handleJsonRpc(inspectReq));
  CHECK(insp1["ok"] == true);
  CHECK(insp1["cache_hit"] == false);
  CHECK(insp1["metrics"]["volume_mm3"] == Catch::Approx(6000.0).epsilon(1e-5));
  REQUIRE(!insp1["echo"].empty());

  const auto insp2 = parseToolText(session.handleJsonRpc(inspectReq));
  CHECK(insp2["ok"] == true);
  CHECK(insp2["cache_hit"] == true);

  const auto clearResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 4},
    {"method", "tools/call"},
    {"params", {{"name", "clear_cache"}, {"arguments", nlohmann::json::object()}}},
  }));
  CHECK(clearResp["cleared"] == true);

  const auto insp3 = parseToolText(session.handleJsonRpc(inspectReq));
  CHECK(insp3["cache_hit"] == false);

  // 3. validate_scad captures echo and syntax diagnostics
  const auto valOk = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 5},
    {"method", "tools/call"},
    {"params",
     {{"name", "validate_scad"}, {"arguments", {{"source", "echo(\"hello\"); cube([5,5,5]);"}}}}},
  }));
  CHECK(valOk["valid"] == true);
  REQUIRE(valOk["echo"].size() == 1);

  const auto valBad = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 6},
    {"method", "tools/call"},
    {"params", {{"name", "validate_scad"}, {"arguments", {{"source", "cube([10, 20, 30];"}}}}},
  }));
  CHECK(valBad["valid"] == false);
  REQUIRE(!valBad["diagnostics"].empty());
  CHECK(valBad["diagnostics"][0]["severity"] == "error");
  CHECK(valBad["diagnostics"][0].contains("line"));

  // 4. list_parameters
  const auto paramResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 7},
    {"method", "tools/call"},
    {"params", {{"name", "list_parameters"}, {"arguments", {{"file", modelPath.generic_string()}}}}},
  }));
  CHECK(paramResp["ok"] == true);
  REQUIRE(paramResp["parameters"].size() >= 2);
  CHECK(paramResp["parameters"][0]["name"] == "w");

  // 5. export_model single & variants batch export
  const fs::path stlSingle = tmpDir / "out" / "single.stl";
  const auto expSingle = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 8},
    {"method", "tools/call"},
    {"params",
     {{"name", "export_model"},
      {"arguments", {{"file", modelPath.generic_string()}, {"output", stlSingle.generic_string()}}}}},
  }));
  CHECK(expSingle["ok"] == true);
  CHECK(fs::exists(stlSingle));
  CHECK(fs::file_size(stlSingle) > 84);

  const fs::path stlVarA = tmpDir / "out" / "var_a.stl";
  const fs::path stlVarB = tmpDir / "out" / "var_b.stl";
  const auto expBatch = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 9},
    {"method", "tools/call"},
    {"params",
     {{"name", "export_model"},
      {"arguments",
       {{"file", modelPath.generic_string()},
        {"variants",
         {{{"name", "small"}, {"params", {{"w", 5}}}, {"output", stlVarA.generic_string()}},
          {{"name", "large"}, {"params", {{"w", 20}}}, {"output", stlVarB.generic_string()}}}}}}}},
  }));
  CHECK(expBatch["ok"] == true);
  REQUIRE(expBatch["exports"].size() == 2);
  CHECK(expBatch["exports"][0]["metrics"]["volume_mm3"] == Catch::Approx(3000.0).epsilon(1e-5));
  CHECK(expBatch["exports"][1]["metrics"]["volume_mm3"] == Catch::Approx(12000.0).epsilon(1e-5));
  CHECK(fs::exists(stlVarA));
  CHECK(fs::exists(stlVarB));

#ifdef ENABLE_OCCT
  const fs::path stepOut = tmpDir / "out" / "single.step";
  const auto expStep = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 10},
    {"method", "tools/call"},
    {"params",
     {{"name", "export_model"},
      {"arguments",
       {{"file", modelPath.generic_string()},
        {"params", {{"w", 10}}},
        {"output", stepOut.generic_string()}}}}},
  }));
  CHECK(expStep["ok"] == true);
  CHECK(expStep["format"] == "step");
  REQUIRE(fs::exists(stepOut));

  const auto inspStep = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 11},
    {"method", "tools/call"},
    {"params", {{"name", "inspect_cad_file"}, {"arguments", {{"file", stepOut.generic_string()}}}}},
  }));
  CHECK(inspStep["ok"] == true);
  CHECK(inspStep["cad"]["format"] == "step");
  CHECK(inspStep["metrics"]["is_manifold"] == true);
  CHECK(inspStep["metrics"]["volume_mm3"] == Catch::Approx(6000.0).epsilon(1e-3));
#endif

  // 6. export_cnc_plates filters process="cnc" parts, deduplicates quantities, and writes DXF + SVG
  if (Feature::ExperimentalPart.is_enabled()) {
    const fs::path cncScad = tmpDir / "cnc_asm.scad";
    {
      std::ofstream ofs(cncScad);
      ofs << "part(\"gusset\", material=\"6061-Al\", process=\"cnc\", thickness=3.175) {\n"
             "  difference() {\n"
             "    cube([60, 40, 3.175]);\n"
             "    translate([15, 20, -1]) cylinder(d=5, h=6, $fn=24);\n"
             "  }\n"
             "}\n"
             "translate([0, 60, 0])\n"
             "  part(\"gusset\", material=\"6061-Al\", process=\"cnc\", thickness=3.175) {\n"
             "    difference() {\n"
             "      cube([60, 40, 3.175]);\n"
             "      translate([15, 20, -1]) cylinder(d=5, h=6, $fn=24);\n"
             "    }\n"
             "  }\n"
             "part(\"spacer\", material=\"PLA\", process=\"3dp\") cylinder(d=20, h=10, $fn=24);\n";
    }
    const fs::path cncOutDir = tmpDir / "cnc_out";
    const auto cncResp = parseToolText(session.handleJsonRpc({
      {"jsonrpc", "2.0"},
      {"id", 12},
      {"method", "tools/call"},
      {"params",
       {{"name", "export_cnc_plates"},
        {"arguments",
         {{"file", cncScad.generic_string()},
          {"out_dir", cncOutDir.generic_string()},
          {"export_svg", true},
          {"tool_diameter_in", 0.125}}}}},
    }));
    CHECK(cncResp["ok"] == true);
    REQUIRE(cncResp["count"] == 1);
    CHECK(cncResp["plates"][0]["plate_name"] == "gusset");
    CHECK(cncResp["plates"][0]["quantity"] == 2);
    CHECK(fs::exists(cncOutDir / "gusset.dxf"));
    CHECK(fs::exists(cncOutDir / "gusset.svg"));
  }

  // 7. render_views supports F5 preview mode (preserving RGBA translucency) & section render mode
  const fs::path previewOutDir = tmpDir / "qa_preview";
  const auto prevResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 14},
    {"method", "tools/call"},
    {"params",
     {{"name", "render_views"},
      {"arguments",
       {{"source",
         "color([1, 0, 0, 1]) cube([20, 20, 20]); translate([5, 5, 5]) color([0, 1, 1, 0.35]) cube([25, "
         "25, 25]);"},
        {"mode", "preview"},
        {"views", {"gui", "top"}},
        {"imgsize", {320, 240}},
        {"out_dir", previewOutDir.generic_string()}}}}},
  }));
  if (prevResp["ok"] == true) {
    CHECK(prevResp["mode"] == "preview");
    REQUIRE(prevResp["views"].size() == 2);
    CHECK(fs::exists(previewOutDir / "view_gui.png"));
    CHECK(fs::exists(previewOutDir / "view_top.png"));
  } else {
    WARN("Skipping GL OffscreenView assertions without active display/GL context: " +
         prevResp.value("error", std::string("")));
  }

  const fs::path secOutDir = tmpDir / "qa_section";
  const auto secResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 15},
    {"method", "tools/call"},
    {"params",
     {{"name", "render_views"},
      {"arguments",
       {{"file", modelPath.generic_string()},
        {"params", {{"w", 10}}},
        {"section", {{"axis", "z"}, {"offset", 15}}},
        {"views", {"iso"}},
        {"imgsize", {320, 240}},
        {"out_dir", secOutDir.generic_string()}}}}},
  }));
  if (secResp["ok"] == true) {
    CHECK(secResp["mode"] == "render");
    REQUIRE(secResp["views"].size() == 1);
    CHECK(fs::exists(secOutDir / "view_iso.png"));
  }

  // 9. render_views mode='studio' supports promotional hero lighting and transparent backdrop
  const fs::path studioOutDir = tmpDir / "qa_studio";
  const auto studioDarkResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 16},
    {"method", "tools/call"},
    {"params",
     {{"name", "render_views"},
      {"arguments",
       {{"source",
         "color([0.75, 0.12, 0.12, 1]) cube([20, 20, 10]); translate([0, 0, 10]) color([0.8, 0.82, "
         "0.85, 1]) cylinder(h = 10, r = 6);"},
        {"mode", "studio"},
        {"views", {"iso"}},
        {"imgsize", {320, 240}},
        {"studio",
         {{"backdrop", "studio_dark"},
          {"lighting", "three_point"},
          {"ssaa", 2},
          {"floor_shadow", true}}},
        {"out_dir", studioOutDir.generic_string()}}}}},
  }));
  if (studioDarkResp["ok"] == true) {
    CHECK(studioDarkResp["mode"] == "studio");
    REQUIRE(studioDarkResp["views"].size() == 1);
    const fs::path darkPng = studioOutDir / "view_iso.png";
    REQUIRE(fs::exists(darkPng));
    CHECK(fs::file_size(darkPng) > 100);
    std::ifstream dfs(darkPng, std::ios::binary);
    char sig[8] = {};
    dfs.read(sig, 8);
    CHECK(std::string(sig, 8) == std::string("\x89PNG\r\n\x1a\n", 8));

    const auto studioTransResp = parseToolText(session.handleJsonRpc({
      {"jsonrpc", "2.0"},
      {"id", 17},
      {"method", "tools/call"},
      {"params",
       {{"name", "render_views"},
        {"arguments",
         {{"source", "color([0.75, 0.12, 0.12, 1]) cube([10, 10, 10]);"},
          {"mode", "studio"},
          {"prefix", "trans"},
          {"views", {"iso"}},
          {"imgsize", {200, 160}},
          {"studio", {{"backdrop", "transparent"}, {"ssaa", 1}, {"floor_shadow", false}}},
          {"out_dir", studioOutDir.generic_string()}}}}},
    }));
    CHECK(studioTransResp["ok"] == true);
    const fs::path transPng = studioOutDir / "trans_iso.png";
    REQUIRE(fs::exists(transPng));
    CHECK(fs::file_size(transPng) > 100);
  } else {
    WARN("Skipping Studio GL assertions without active display/GL context: " +
         studioDarkResp.value("error", std::string("")));
  }

  // Invalid studio backdrop rejected before render
  const auto badStudioResp = parseToolText(session.handleJsonRpc({
    {"jsonrpc", "2.0"},
    {"id", 18},
    {"method", "tools/call"},
    {"params",
     {{"name", "render_views"},
      {"arguments",
       {{"source", "cube(5);"}, {"mode", "studio"}, {"studio", {{"backdrop", "invalid_backdrop"}}}}}}},
  }));
  CHECK(badStudioResp["ok"] == false);

  // 10. Multi-frame $t animation reuses GPU LeafVBOCache across translated & mirrored parts
  const fs::path animOutDir = tmpDir / "qa_anim";
  const std::string animSrc =
    "module arm() { difference() { cube([20, 8, 6]); translate([14, 4, -1]) cylinder(h = 8, d = 4, $fn "
    "= 24); } }\n"
    "color([0.8, 0.15, 0.15, 1]) translate([$t * 25, 0, 0]) arm();\n"
    "color([0.8, 0.15, 0.15, 1]) translate([0, $t * 15, 10]) mirror([1, 0, 0]) arm();\n"
    "color([0.2, 0.7, 0.9, 0.45]) translate([0, -12, 0]) cube([25, 4, 18]);\n";

  auto renderAnimFrame = [&](int rpcId, const std::string& prefix, double tVal) {
    return parseToolText(session.handleJsonRpc({
      {"jsonrpc", "2.0"},
      {"id", rpcId},
      {"method", "tools/call"},
      {"params",
       {{"name", "render_views"},
        {"arguments",
         {{"source", animSrc},
          {"params", {{"$t", tVal}}},
          {"mode", "preview"},
          {"prefix", prefix},
          {"views", {"iso"}},
          {"imgsize", {240, 180}},
          {"out_dir", animOutDir.generic_string()}}}}},
    }));
  };

  const auto f1 = renderAnimFrame(19, "f1", 0.0);
  if (f1["ok"] == true) {
    CHECK(f1["vbo_cache_misses"].get<size_t>() > 0);
    const auto f2 = renderAnimFrame(20, "f2", 0.35);
    REQUIRE(f2["ok"] == true);
    CHECK(f2["vbo_cache_misses"] == 0);
    CHECK(f2["vbo_cache_hits"].get<size_t>() >= 3);

    const auto f3 = renderAnimFrame(21, "f3", 0.7);
    REQUIRE(f3["ok"] == true);
    CHECK(f3["vbo_cache_misses"] == 0);
    CHECK(f3["vbo_cache_hits"].get<size_t>() >= 3);

    auto readBytes = [](const fs::path& p) {
      std::ifstream ifs(p, std::ios::binary);
      return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    };
    const std::string p1 = readBytes(animOutDir / "f1_iso.png");
    const std::string p3 = readBytes(animOutDir / "f3_iso.png");
    CHECK(p1.size() > 100);
    CHECK(p3.size() > 100);
    CHECK(p1 != p3);
  } else {
    WARN("Skipping multi-frame VBO cache assertions without active display/GL context: " +
         f1.value("error", std::string("")));
  }
}
