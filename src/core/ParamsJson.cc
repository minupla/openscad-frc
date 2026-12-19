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

#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

bool isValidScadIdentifier(const std::string& key)
{
  if (key.empty()) return false;
  const unsigned char first = static_cast<unsigned char>(key[0]);
  if (!(std::isalpha(first) || first == '_' || first == '$')) {
    return false;
  }
  for (size_t i = 1; i < key.size(); ++i) {
    const unsigned char ch = static_cast<unsigned char>(key[i]);
    if (!(std::isalnum(ch) || ch == '_' || ch == '$')) {
      return false;
    }
  }
  return true;
}

std::string escapeScadString(const std::string& s)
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

std::string jsonValueToScadLiteral(const nlohmann::json& val, const std::string& key)
{
  if (val.is_null()) {
    return "undef";
  }
  if (val.is_boolean()) {
    return val.get<bool>() ? "true" : "false";
  }
  if (val.is_number_integer()) {
    return std::to_string(val.get<int64_t>());
  }
  if (val.is_number_unsigned()) {
    return std::to_string(val.get<uint64_t>());
  }
  if (val.is_number_float()) {
    const double d = val.get<double>();
    if (!std::isfinite(d)) {
      throw std::invalid_argument("Non-finite number for parameter '" + key + "'");
    }
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(17) << d;
    return oss.str();
  }
  if (val.is_string()) {
    return escapeScadString(val.get<std::string>());
  }
  if (val.is_array()) {
    std::string out = "[";
    for (size_t i = 0; i < val.size(); ++i) {
      if (i > 0) out += ", ";
      out += jsonValueToScadLiteral(val[i], key);
    }
    out += "]";
    return out;
  }
  throw std::invalid_argument("Unsupported JSON object value for parameter '" + key + "'");
}

}  // namespace

std::string jsonParamsToScadAssignments(const nlohmann::json& params)
{
  if (params.is_null()) {
    return "";
  }
  if (!params.is_object()) {
    throw std::invalid_argument("params must be a JSON object");
  }
  std::string out;
  for (auto it = params.begin(); it != params.end(); ++it) {
    const std::string& key = it.key();
    if (!isValidScadIdentifier(key)) {
      throw std::invalid_argument("Invalid OpenSCAD parameter name: '" + key + "'");
    }
    out += key;
    out += " = ";
    out += jsonValueToScadLiteral(it.value(), key);
    out += ";\n";
  }
  return out;
}
