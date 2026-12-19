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

#include "geometry/GeometryInspector.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "geometry/PolySet.h"
#include "geometry/Polygon2d.h"

namespace {

std::shared_ptr<PolySet> makeBox(double x0, double y0, double z0, double x1, double y1, double z1)
{
  auto ps = std::make_shared<PolySet>(3);
  ps->setTriangular(true);
  ps->vertices = {
    {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
    {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1},
  };
  ps->indices = {
    {0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
    {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5},
  };
  return ps;
}

}  // namespace

TEST_CASE("inspectGeometry reports bbox, volume, surface area, CoG, and grounding for a 3D box",
          "[geometry]")
{
  auto box = makeBox(0.0, 0.0, 0.0, 10.0, 20.0, 30.0);
  const auto info = inspectGeometry(box);
  REQUIRE(info["dimension"] == 3);
  CHECK(info["is_manifold"] == true);
  CHECK(info["grounded"] == true);
  CHECK(info["triangles"] == 12);
  CHECK(info["bbox"]["size"][0].get<double>() == Catch::Approx(10.0));
  CHECK(info["bbox"]["size"][1].get<double>() == Catch::Approx(20.0));
  CHECK(info["bbox"]["size"][2].get<double>() == Catch::Approx(30.0));
  CHECK(info["volume_mm3"].get<double>() == Catch::Approx(6000.0).epsilon(1e-3));
  CHECK(info["surface_area_mm2"].get<double>() == Catch::Approx(2200.0).epsilon(1e-3));
  CHECK(info["center_of_gravity"][0].get<double>() == Catch::Approx(5.0).margin(1e-3));
  CHECK(info["center_of_gravity"][1].get<double>() == Catch::Approx(10.0).margin(1e-3));
  CHECK(info["center_of_gravity"][2].get<double>() == Catch::Approx(15.0).margin(1e-3));
}

TEST_CASE("inspectGeometry flags open non-manifold meshes and ungrounded parts", "[geometry]")
{
  auto open = makeBox(0.0, 0.0, 5.0, 10.0, 10.0, 15.0);
  open->indices.pop_back();
  const auto info = inspectGeometry(open);
  CHECK(info["is_manifold"] == false);
  CHECK(info["grounded"] == false);
}

TEST_CASE("inspectGeometry computes 2D polygon area and bbox", "[geometry]")
{
  Outline2d rect;
  rect.vertices = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 5.0}, {0.0, 5.0}};
  auto poly = std::make_shared<Polygon2d>(rect);
  const auto info = inspectGeometry(poly);
  REQUIRE(info["dimension"] == 2);
  CHECK(info["bbox"]["size"][0].get<double>() == Catch::Approx(10.0));
  CHECK(info["bbox"]["size"][1].get<double>() == Catch::Approx(5.0));
  CHECK(info["area_mm2"].get<double>() == Catch::Approx(50.0).epsilon(1e-3));
}
