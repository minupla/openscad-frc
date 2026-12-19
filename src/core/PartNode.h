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

/*!
 * Experimental AST node attaching physical/manufacturing metadata (name, material, density,
 * process, thickness, infill, mass override, part number, vendor, color, BOM/collision flags)
 * to child geometry. Enabled via `--enable=part` (`Feature::ExperimentalPart`).
 */

#pragma once

#include <optional>
#include <string>

#include "core/BaseVisitable.h"
#include "core/ModuleInstantiation.h"
#include "core/node.h"
#include "geometry/linalg.h"

class PartNode : public AbstractNode
{
public:
  VISITABLE();
  PartNode(const ModuleInstantiation *mi) : AbstractNode(mi) {}
  std::string toString() const override;
  std::string name() const override;
  std::string verbose_name() const override;

  std::string part_name;
  std::string material;
  std::optional<double> density_g_cm3;
  std::string process;
  std::optional<double> thickness_mm;
  std::optional<double> infill;
  std::optional<double> mass_override_g;
  std::string part_number;
  std::string vendor;
  Color4f color;
  bool exclude_from_bom{false};
  bool exclude_from_collision{false};
};
