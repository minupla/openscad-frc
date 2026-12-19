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

#include "io/import_step.h"

#include <boost/algorithm/string.hpp>
#include <filesystem>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

#include "geometry/GeometryInspector.h"
#include "geometry/PolySet.h"
#include "geometry/linalg.h"
#include "io/fileutils.h"
#include "io/occt_step_bridge.h"
#include "utils/printutils.h"

namespace fs = std::filesystem;

namespace {

struct CachedStepData {
  std::shared_ptr<const PolySet> polyset;
  nlohmann::json metadata;
};

std::mutex& stepCacheMutex()
{
  static std::mutex m;
  return m;
}

std::unordered_map<std::string, CachedStepData>& stepCacheMap()
{
  static std::unordered_map<std::string, CachedStepData> cache;
  return cache;
}

std::pair<std::shared_ptr<const PolySet>, nlohmann::json> loadAndCacheStep(
  const fs::path& rawPath, double linDefl, double angDefl, const std::string& filterId,
  const Location& loc, std::string& outError)
{
#ifndef ENABLE_OCCT
  (void)rawPath;
  (void)linDefl;
  (void)angDefl;
  (void)filterId;
  (void)loc;
  outError = "STEP support requires OpenCASCADE (ENABLE_OCCT=ON)";
  return {nullptr, {}};
#else
  std::error_code ec;
  fs::path canonPath = fs::weakly_canonical(rawPath, ec);
  if (ec || canonPath.empty()) canonPath = rawPath;

  if (!fs::exists(canonPath, ec) || !fs::is_regular_file(canonPath, ec)) {
    outError = "STEP file not found: " + rawPath.generic_string();
    return {nullptr, {}};
  }

  const int64_t mtime = fs_timestamp(canonPath);
  const uintmax_t fsize = fs::file_size(canonPath, ec);
  const std::string filterLower = boost::algorithm::to_lower_copy(filterId);

  std::ostringstream keyOss;
  keyOss << canonPath.generic_string() << "|" << mtime << "|" << fsize << "|" << linDefl << "|"
         << angDefl << "|" << filterLower;
  const std::string cacheKey = keyOss.str();

  {
    std::lock_guard<std::mutex> lock(stepCacheMutex());
    auto it = stepCacheMap().find(cacheKey);
    if (it != stepCacheMap().end()) {
      return {it->second.polyset, it->second.metadata};
    }
  }

  const OcctStepMeshResult bridge =
    occtReadStepFile(canonPath.generic_string(), linDefl, angDefl, filterLower);
  if (!bridge.ok) {
    outError = bridge.error;
    if (!loc.isNone()) {
      LOG(message_group::Error, "%1$s, import() at line %2$d", outError, loc.firstLine());
    }
    return {nullptr, {}};
  }

  auto ps = std::make_unique<PolySet>(3);
  ps->setTriangular(true);
  ps->vertices.reserve(bridge.vertices.size());
  for (const auto& v : bridge.vertices) {
    ps->vertices.emplace_back(v[0], v[1], v[2]);
  }
  ps->indices.reserve(bridge.triangles.size());
  for (const auto& t : bridge.triangles) {
    ps->indices.push_back({t[0], t[1], t[2]});
  }
  if (!bridge.colors.empty() && bridge.color_indices.size() == bridge.triangles.size()) {
    ps->colors.reserve(bridge.colors.size());
    for (const auto& c : bridge.colors) {
      ps->colors.emplace_back(c[0], c[1], c[2], c[3]);
    }
    ps->color_indices = bridge.color_indices;
  }

  nlohmann::json compTree = nlohmann::json::array();
  for (const auto& c : bridge.components) {
    compTree.push_back({{"name", c.name}, {"path", c.path}});
  }

  std::shared_ptr<const PolySet> sharedPs(std::move(ps));
  const BoundingBox bb = sharedPs->getBoundingBox();
  const Vector3d bmin = bb.min();
  const Vector3d bmax = bb.max();
  const Vector3d bsz = bb.sizes();
  const Vector3d bctr = bb.center();
  nlohmann::json meta = {
    {"format", "step"},
    {"occt_version", bridge.occt_version},
    {"file", canonPath.generic_string()},
    {"file_size_bytes", fsize},
    {"source_length_units", bridge.source_length_units},
    {"target_unit", "mm"},
    {"vertex_count", sharedPs->vertices.size()},
    {"triangle_count", sharedPs->indices.size()},
    {"bbox_mm",
     {
       {"min", {bmin.x(), bmin.y(), bmin.z()}},
       {"max", {bmax.x(), bmax.y(), bmax.z()}},
       {"size", {bsz.x(), bsz.y(), bsz.z()}},
       {"center", {bctr.x(), bctr.y(), bctr.z()}},
     }},
    {"component_count", compTree.size()},
    {"components", std::move(compTree)},
    {"color_count", sharedPs->colors.size()},
  };

  {
    std::lock_guard<std::mutex> lock(stepCacheMutex());
    if (stepCacheMap().size() >= 64) {
      stepCacheMap().clear();
    }
    stepCacheMap().emplace(cacheKey, CachedStepData{sharedPs, meta});
  }

  return {sharedPs, meta};
#endif
}

}  // namespace

std::unique_ptr<PolySet> import_step(const std::string& filename, const CurveDiscretizer& discretizer,
                                     const boost::optional<std::string>& filter_id, const Location& loc)
{
  if (filename.empty()) {
    return PolySet::createEmpty();
  }
  const double linDefl = discretizer.getStepLinearDeflection();
  const double angDefl = discretizer.getStepAngularDeflectionRad();
  std::string err;
  auto [cachedPs, meta] =
    loadAndCacheStep(fs::u8path(filename), linDefl, angDefl, filter_id.value_or(""), loc, err);
  (void)meta;
  if (!err.empty()) {
    LOG(message_group::Error, "%1$s, import() at line %2$d", err, loc.firstLine());
    return PolySet::createEmpty();
  }
  if (!cachedPs) {
    return PolySet::createEmpty();
  }
  return std::unique_ptr<PolySet>(static_cast<PolySet *>(cachedPs->copy().release()));
}

nlohmann::json inspect_step_file(const fs::path& path, const std::string& filter_id,
                                 bool compute_geometry)
{
  std::string err;
  auto [cachedPs, meta] = loadAndCacheStep(path, 0.05, 0.21, filter_id, Location::NONE, err);
  if (!err.empty() || !cachedPs) {
    return {{"ok", false}, {"error", err.empty() ? "Failed to read STEP file" : err}};
  }
  nlohmann::json result = {
    {"ok", true},
    {"cad", meta},
  };
  if (compute_geometry) {
    result["metrics"] = inspectGeometry(cachedPs);
  }
  return result;
}
