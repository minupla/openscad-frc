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

#include "core/ParamsJson.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <stdexcept>

TEST_CASE("jsonParamsToScadAssignments formats typed JSON values safely", "[params_json]")
{
  const nlohmann::json params = {
    {"width", 42},
    {"wall", 3.25},
    {"enabled", true},
    {"label", "Bracket \"A\"\nRev\\2"},
    {"dims", nlohmann::json::array({10, 20, 30})},
    {"$fn", 64},
    {"optional", nullptr},
  };
  const std::string scad = jsonParamsToScadAssignments(params);
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("width = 42;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("wall = 3.25;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("enabled = true;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("label = \"Bracket \\\"A\\\"\\nRev\\\\2\";"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("dims = [10, 20, 30];"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("$fn = 64;"));
  CHECK_THAT(scad, Catch::Matchers::ContainsSubstring("optional = undef;"));
}

TEST_CASE("jsonParamsToScadAssignments rejects invalid identifiers and non-objects", "[params_json]")
{
  CHECK(jsonParamsToScadAssignments(nullptr).empty());
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json::array({1, 2})), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"1bad", 1}}), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"x;cube(1)", 1}}), std::invalid_argument);
  CHECK_THROWS_AS(jsonParamsToScadAssignments(nlohmann::json{{"nested", {{"a", 1}}}}),
                  std::invalid_argument);
}
