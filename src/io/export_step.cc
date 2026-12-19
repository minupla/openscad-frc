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
 *  software in the executable aside from CGAL.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 *
 */

#include "io/export.h"

#include <array>
#include <memory>
#include <ostream>
#include <vector>

#include "geometry/Geometry.h"
#include "geometry/PolySet.h"
#include "geometry/PolySetUtils.h"
#include "io/occt_step_bridge.h"
#include "utils/printutils.h"

void export_step(const std::shared_ptr<const Geometry>& geom, std::ostream& output,
                 const ExportInfo& exportInfo)
{
#ifdef ENABLE_OCCT
  std::shared_ptr<const PolySet> out = PolySetUtils::getGeometryAsPolySet(geom);
  if (!out || out->isEmpty()) {
    LOG(message_group::Warning, "Cannot export empty geometry to STEP");
    return;
  }
  if (!out->isTriangular()) {
    out = PolySetUtils::tessellate_faces(*out);
  }
  if (!out || out->indices.empty()) {
    LOG(message_group::Warning, "Cannot export empty tessellation to STEP");
    return;
  }

  std::vector<std::array<double, 3>> verts;
  verts.reserve(out->vertices.size());
  for (const auto& v : out->vertices) {
    verts.push_back({v.x(), v.y(), v.z()});
  }
  std::vector<std::array<int, 3>> tris;
  tris.reserve(out->indices.size());
  for (const auto& poly : out->indices) {
    if (poly.size() >= 3) {
      tris.push_back({poly[0], poly[1], poly[2]});
    }
  }

  const OcctStepWriteResult res = occtWriteStepSolid(verts, tris, exportInfo.title);
  if (!res.ok) {
    LOG(message_group::Error, "%1$s", res.error);
    output.setstate(std::ios::failbit);
    return;
  }

  output.write(res.step_bytes.data(), static_cast<std::streamsize>(res.step_bytes.size()));
#else
  (void)geom;
  (void)exportInfo;
  LOG(message_group::Error,
      "STEP export is disabled because OpenSCAD was built without OpenCASCADE (ENABLE_OCCT=OFF)");
  output.setstate(std::ios::failbit);
#endif
}
