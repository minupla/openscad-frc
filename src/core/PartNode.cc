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

#include "core/PartNode.h"

#include <cmath>

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

#include "Feature.h"
#include "core/Builtins.h"
#include "core/Children.h"
#include "core/ColorUtil.h"
#include "core/ModuleInstantiation.h"
#include "core/Parameters.h"
#include "core/module.h"
#include "geometry/linalg.h"
#include "utils/printutils.h"

namespace {

constexpr double GRAMS_PER_LB = 453.59237;

std::string escapePartString(const std::string& s)
{
  std::string out;
  out.reserve(s.size() + 2);
  out.push_back('"');
  for (const char ch : s) {
    switch (ch) {
    case '\\': out += "\\\\"; break;
    case '"':  out += "\\\""; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:   out.push_back(ch); break;
    }
  }
  out.push_back('"');
  return out;
}

std::string formatDouble(double v)
{
  std::ostringstream oss;
  oss.imbue(std::locale::classic());
  oss << std::setprecision(12) << v;
  return oss.str();
}

}  // namespace

static std::shared_ptr<AbstractNode> builtin_part(const ModuleInstantiation *inst, Arguments arguments,
                                                  const Children& children)
{
  auto node = std::make_shared<PartNode>(inst);

  Parameters parameters = Parameters::parse(
    std::move(arguments), inst->location(),
    {"name", "material", "density", "process", "thickness", "infill", "mass_g", "mass_lb", "part_number",
     "vendor", "color", "alpha", "exclude_from_bom", "exclude_from_collision"});

  if (parameters["name"].type() == Value::Type::STRING) {
    node->part_name = parameters["name"].toString();
  } else if (parameters["name"].type() != Value::Type::UNDEFINED) {
    LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
        "part() expects 'name' to be a string");
  }

  if (parameters["material"].type() == Value::Type::STRING) {
    node->material = parameters["material"].toString();
  }
  if (parameters["density"].type() == Value::Type::NUMBER) {
    const double d = parameters["density"].toDouble();
    if (d >= 0.0) {
      node->density_g_cm3 = d;
    } else {
      LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
          "part() expects non-negative 'density' in g/cm^3");
    }
  }
  if (parameters["process"].type() == Value::Type::STRING) {
    node->process = parameters["process"].toString();
  }
  if (parameters["thickness"].type() == Value::Type::NUMBER) {
    node->thickness_mm = parameters["thickness"].toDouble();
  }
  if (parameters["infill"].type() == Value::Type::NUMBER) {
    double inf = parameters["infill"].toDouble();
    if (inf > 1.0) {
      inf /= 100.0;
    }
    node->infill = std::clamp(inf, 0.0, 1.0);
  }
  if (parameters["mass_g"].type() == Value::Type::NUMBER) {
    node->mass_override_g = parameters["mass_g"].toDouble();
  } else if (parameters["mass_lb"].type() == Value::Type::NUMBER) {
    node->mass_override_g = parameters["mass_lb"].toDouble() * GRAMS_PER_LB;
  }
  if (parameters["part_number"].type() == Value::Type::STRING) {
    node->part_number = parameters["part_number"].toString();
  }
  if (parameters["vendor"].type() == Value::Type::STRING) {
    node->vendor = parameters["vendor"].toString();
  }

  parameters.set_caller("part");
  if (parameters["color"].type() == Value::Type::VECTOR) {
    const auto& vec = parameters["color"].toVector();
    bool valid = vec.size() == 3 || vec.size() == 4;
    for (const auto& v : vec) {
      if (v.type() != Value::Type::NUMBER || !std::isfinite(v.toDouble())) valid = false;
    }
    if (valid) {
      Vector4f color;
      for (size_t i = 0; i < 4; ++i) {
        color[i] = i < vec.size() ? static_cast<float>(vec[i].toDouble()) : 1.0f;
        if (color[i] > 1.0f || color[i] < 0.0f) {
          LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
              "part() expects color values between 0.0 and 1.0. Value of %1$.1f is out of range",
              color[i]);
        }
      }
      node->color = color;
    } else {
      LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
          "part() expects color to be a list of 3 or 4 numbers, got %1$s",
          parameters["color"].toEchoStringNoThrow());
    }
  } else if (parameters["color"].type() == Value::Type::STRING) {
    const auto colorname = parameters["color"].toString();
    const auto parsed_color = OpenSCAD::parse_color(colorname);
    if (parsed_color) {
      node->color = *parsed_color;
    } else if (!colorname.empty() && colorname[0] == '#') {
      LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
          "Invalid hex color \"%1$s\" (use #rgb, #rgba, #rrggbb or #rrggbbaa)", colorname);
    } else {
      LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
          "part() unknown or invalid color \"%1$s\"", colorname);
    }
  } else if (parameters["color"].isDefined()) {
    LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
        "part() expects color to be a color name, a hex color string or a list of 3 or 4 numbers, got "
        "%1$s",
        parameters["color"].toEchoStringNoThrow());
  }
  double alpha = 1.0;
  if (parameters.validate_number("alpha", alpha)) {
    node->color.setAlpha(static_cast<float>(alpha));
    if (alpha < 0.0 || alpha > 1.0) {
      LOG(message_group::Warning, inst->location(), parameters.documentRoot(),
          "part() expects alpha between 0.0 and 1.0. Value of %1$.1f is out of range", alpha);
    }
  }

  if (parameters["exclude_from_bom"].type() == Value::Type::BOOL) {
    node->exclude_from_bom = parameters["exclude_from_bom"].toBool();
  }
  if (parameters["exclude_from_collision"].type() == Value::Type::BOOL) {
    node->exclude_from_collision = parameters["exclude_from_collision"].toBool();
  }

  return children.instantiate(node);
}

std::string PartNode::toString() const
{
  std::ostringstream oss;
  oss.imbue(std::locale::classic());
  oss << "part(name = " << escapePartString(this->part_name);
  if (!this->material.empty()) {
    oss << ", material = " << escapePartString(this->material);
  }
  if (this->density_g_cm3) {
    oss << ", density = " << formatDouble(*this->density_g_cm3);
  }
  if (!this->process.empty()) {
    oss << ", process = " << escapePartString(this->process);
  }
  if (this->thickness_mm) {
    oss << ", thickness = " << formatDouble(*this->thickness_mm);
  }
  if (this->infill) {
    oss << ", infill = " << formatDouble(*this->infill);
  }
  if (this->mass_override_g) {
    oss << ", mass_g = " << formatDouble(*this->mass_override_g);
  }
  if (!this->part_number.empty()) {
    oss << ", part_number = " << escapePartString(this->part_number);
  }
  if (!this->vendor.empty()) {
    oss << ", vendor = " << escapePartString(this->vendor);
  }
  if (this->color.hasRgb() || this->color.hasAlpha()) {
    oss << ", color = [" << formatDouble(this->color.r()) << ", " << formatDouble(this->color.g())
        << ", " << formatDouble(this->color.b()) << ", " << formatDouble(this->color.a()) << "]";
  }
  if (this->exclude_from_bom) {
    oss << ", exclude_from_bom = true";
  }
  if (this->exclude_from_collision) {
    oss << ", exclude_from_collision = true";
  }
  oss << ")";
  return oss.str();
}

std::string PartNode::name() const
{
  return "part";
}

std::string PartNode::verbose_name() const
{
  if (this->part_name.empty()) {
    return "part";
  }
  return "part(\"" + this->part_name + "\")";
}

void register_builtin_part()
{
  Builtins::init("part", new BuiltinModule(builtin_part, &Feature::ExperimentalPart),
                 {
                   "part(name, material = \"6061-Al\", process = \"cnc\", ...)",
                   "part(\"plate\", material = \"polycarbonate\", thickness = 3.175)",
                   "part(\"roller\", material = \"PLA\", process = \"3dp\", infill = 25)",
                   "part(\"stepper_nema17\", process = \"cots\", mass_g = 280, vendor = \"OMC\")",
                 });
}
