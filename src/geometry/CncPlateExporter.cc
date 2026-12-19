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

#include "geometry/CncPlateExporter.h"

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>
#include <algorithm>
#include <boost/algorithm/string/case_conv.hpp>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

#include "clipper2/clipper.h"
#include "geometry/ClipperUtils.h"
#include "geometry/PolySet.h"
#include "geometry/PolySetUtils.h"
#include "geometry/Polygon2d.h"
#include "geometry/linalg.h"
#include "io/export.h"
#include "io/fileutils.h"
#ifdef ENABLE_MANIFOLD
#include <manifold/manifold.h>

#include "geometry/manifold/ManifoldGeometry.h"
#include "geometry/manifold/manifoldutils.h"
#endif

namespace fs = std::filesystem;

namespace {

constexpr double MM_PER_INCH = 25.4;
constexpr double COS_2_DEG = 0.9993908270190958;
constexpr double COS_0_1_DEG = 0.9999984769132877;
constexpr double PI_VAL = 3.14159265358979323846;

std::string sanitizeToken(const std::string& raw)
{
  std::string out;
  out.reserve(raw.size());
  for (unsigned char ch : raw) {
    if (std::isalnum(ch) || ch == '-' || ch == '_') {
      out.push_back(static_cast<char>(ch));
    } else if (ch == ' ' || ch == '.' || ch == '/' || ch == '\\') {
      if (out.empty() || out.back() != '_') out.push_back('_');
    }
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out.empty() ? "plate" : out;
}

std::string formatDimLabel(double val)
{
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(3) << val;
  std::string s = oss.str();
  const size_t dot = s.find('.');
  if (dot != std::string::npos) {
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
  }
  if (s == "-0" || s.empty()) s = "0";
  return s;
}

Eigen::Vector3d canonicalizeUndirected(const Eigen::Vector3d& v)
{
  const double ax = std::abs(v.x());
  const double ay = std::abs(v.y());
  const double az = std::abs(v.z());
  if (ax >= ay && ax >= az) {
    return (v.x() < 0.0) ? Eigen::Vector3d(-v) : v;
  }
  if (ay >= az) {
    return (v.y() < 0.0) ? Eigen::Vector3d(-v) : v;
  }
  return (v.z() < 0.0) ? Eigen::Vector3d(-v) : v;
}

Eigen::Vector3d snapToCanonicalAxis(const Eigen::Vector3d& v)
{
  static const Eigen::Vector3d kAxes[6] = {
    Eigen::Vector3d(1, 0, 0),  Eigen::Vector3d(-1, 0, 0), Eigen::Vector3d(0, 1, 0),
    Eigen::Vector3d(0, -1, 0), Eigen::Vector3d(0, 0, 1),  Eigen::Vector3d(0, 0, -1),
  };
  for (const auto& ax : kAxes) {
    if (v.dot(ax) > COS_0_1_DEG) {
      return ax;
    }
  }
  return v.normalized();
}

struct NormalBucket {
  Eigen::Vector3d dir = Eigen::Vector3d::Zero();
  double area = 0.0;
};

struct OrientedPlate {
  Transform3d world_to_plate = Transform3d::Identity();
  double size_x_mm = 0.0;
  double size_y_mm = 0.0;
  double thickness_mm = 0.0;
  bool flipped_for_pockets = false;
  std::vector<double> horizontal_face_zs;
};

struct TriInfo {
  Eigen::Vector3d v0;
  Eigen::Vector3d v1;
  Eigen::Vector3d v2;
  Eigen::Vector3d normal;
  double area = 0.0;
};

OrientedPlate computePlateOrientation(const PolySet& ps, const std::string& orientMode,
                                      double zToleranceMm)
{
  OrientedPlate res;
  std::vector<TriInfo> tris;
  tris.reserve(ps.indices.size());
  double totalArea = 0.0;

  for (const auto& idx : ps.indices) {
    if (idx.size() < 3) continue;
    const Eigen::Vector3d& a = ps.vertices[idx[0]];
    for (size_t k = 1; k + 1 < idx.size(); ++k) {
      const Eigen::Vector3d& b = ps.vertices[idx[k]];
      const Eigen::Vector3d& c = ps.vertices[idx[k + 1]];
      const Eigen::Vector3d cr = (b - a).cross(c - a);
      const double area = 0.5 * cr.norm();
      if (area > 1e-6) {
        tris.push_back({a, b, c, cr / (2.0 * area), area});
        totalArea += area;
      }
    }
  }

  Eigen::Matrix3d rot = Eigen::Matrix3d::Identity();
  const std::string mode = boost::algorithm::to_lower_copy(orientMode);

  if (mode == "xy" || mode == "none") {
    rot = Eigen::Matrix3d::Identity();
  } else if (mode == "xz") {
    // Rotate -90 deg around X: original (x, y, z) -> (x, z, -y)
    rot << 1, 0, 0, 0, 0, 1, 0, -1, 0;
  } else if (mode == "yz") {
    // Rotate +90 deg around Y: original (x, y, z) -> (z, y, -x)
    rot << 0, 0, 1, 0, 1, 0, -1, 0, 0;
  } else {
    // Auto-orient: find principal face normal (n_z) by area-weighted normal bucketing.
    std::vector<NormalBucket> buckets;
    for (const auto& t : tris) {
      const Eigen::Vector3d cn = canonicalizeUndirected(t.normal);
      bool matched = false;
      for (auto& bk : buckets) {
        if (bk.dir.normalized().dot(cn) > COS_2_DEG) {
          bk.dir += t.area * cn;
          bk.area += t.area;
          matched = true;
          break;
        }
      }
      if (!matched) {
        buckets.push_back({t.area * cn, t.area});
      }
    }

    Eigen::Vector3d nZ(0, 0, 1);
    auto bestBucket =
      std::max_element(buckets.begin(), buckets.end(),
                       [](const NormalBucket& a, const NormalBucket& b) { return a.area < b.area; });

    if (bestBucket != buckets.end() && totalArea > 0.0 && bestBucket->area > 0.20 * totalArea) {
      nZ = snapToCanonicalAxis(bestBucket->dir.normalized());
    } else if (!ps.vertices.empty()) {
      Eigen::Vector3d mean = Eigen::Vector3d::Zero();
      for (const auto& v : ps.vertices) mean += v;
      mean /= static_cast<double>(ps.vertices.size());
      Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
      for (const auto& v : ps.vertices) {
        const Eigen::Vector3d d = v - mean;
        cov += d * d.transpose();
      }
      Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
      if (eig.info() == Eigen::Success) {
        nZ = snapToCanonicalAxis(eig.eigenvectors().col(0).normalized());
      }
    }

    // Choose planar X axis (u) orthogonal to nZ from dominant perimeter face normals.
    std::vector<NormalBucket> edgeBuckets;
    for (const auto& t : tris) {
      if (std::abs(t.normal.dot(nZ)) < 0.035) {
        Eigen::Vector3d proj = t.normal - t.normal.dot(nZ) * nZ;
        const double pn = proj.norm();
        if (pn < 1e-6) continue;
        proj = canonicalizeUndirected(proj / pn);
        bool matched = false;
        for (auto& bk : edgeBuckets) {
          if (bk.dir.normalized().dot(proj) > COS_2_DEG) {
            bk.dir += t.area * proj;
            bk.area += t.area;
            matched = true;
            break;
          }
        }
        if (!matched) {
          edgeBuckets.push_back({t.area * proj, t.area});
        }
      }
    }

    Eigen::Vector3d u;
    if (!edgeBuckets.empty()) {
      auto bestEdge =
        std::max_element(edgeBuckets.begin(), edgeBuckets.end(),
                         [](const NormalBucket& a, const NormalBucket& b) { return a.area < b.area; });
      u = bestEdge->dir.normalized();
    } else {
      const Eigen::Vector3d ref =
        (std::abs(nZ.x()) < 0.9) ? Eigen::Vector3d(1, 0, 0) : Eigen::Vector3d(0, 1, 0);
      u = ref - ref.dot(nZ) * nZ;
    }
    u = (u - u.dot(nZ) * nZ).normalized();
    const Eigen::Vector3d uSnapped = snapToCanonicalAxis(u);
    if (std::abs(uSnapped.dot(nZ)) < 1e-5) {
      u = uSnapped;
    }
    Eigen::Vector3d v = nZ.cross(u).normalized();
    u = v.cross(nZ).normalized();

    // Align longest planar span with +X.
    double minU = std::numeric_limits<double>::max();
    double maxU = std::numeric_limits<double>::lowest();
    double minV = std::numeric_limits<double>::max();
    double maxV = std::numeric_limits<double>::lowest();
    double minZ = std::numeric_limits<double>::max();
    double maxZ = std::numeric_limits<double>::lowest();
    for (const auto& pt : ps.vertices) {
      const double pu = pt.dot(u);
      const double pv = pt.dot(v);
      const double pz = pt.dot(nZ);
      minU = std::min(minU, pu);
      maxU = std::max(maxU, pu);
      minV = std::min(minV, pv);
      maxV = std::max(maxV, pv);
      minZ = std::min(minZ, pz);
      maxZ = std::max(maxZ, pz);
    }
    if ((maxV - minV) > (maxU - minU) + 1e-3) {
      const Eigen::Vector3d newU = v;
      const Eigen::Vector3d newV = -u;
      u = newU;
      v = newV;
    }
    // Break 180-degree in-plane symmetry consistently so upright XY plates stay unrotated.
    if (canonicalizeUndirected(u).dot(u) < 0.0) {
      u = -u;
      v = -v;
    }

    // Check pocket-side up: compare solid horizontal face area at z_min vs z_max.
    // Pockets removed from a face reduce its area relative to the solid opposite face.
    double areaZmin = 0.0;
    double areaZmax = 0.0;
    for (const auto& t : tris) {
      if (std::abs(t.normal.dot(nZ)) > 0.99) {
        const double cz = ((t.v0 + t.v1 + t.v2) / 3.0).dot(nZ);
        if (std::abs(cz - minZ) <= zToleranceMm) areaZmin += t.area;
        if (std::abs(cz - maxZ) <= zToleranceMm) areaZmax += t.area;
      }
    }
    if (areaZmin + 1e-2 < areaZmax) {
      nZ = -nZ;
      v = -v;
      res.flipped_for_pockets = true;
    }

    rot.row(0) = u.transpose();
    rot.row(1) = v.transpose();
    rot.row(2) = nZ.transpose();
  }

  Eigen::Vector3d bmin = Eigen::Vector3d::Constant(std::numeric_limits<double>::max());
  Eigen::Vector3d bmax = Eigen::Vector3d::Constant(std::numeric_limits<double>::lowest());
  for (const auto& pt : ps.vertices) {
    const Eigen::Vector3d tp = rot * pt;
    bmin = bmin.cwiseMin(tp);
    bmax = bmax.cwiseMax(tp);
  }
  if (ps.vertices.empty()) {
    bmin.setZero();
    bmax.setZero();
  }

  Eigen::Vector3d shift = (mode == "none") ? Eigen::Vector3d::Zero() : Eigen::Vector3d(-bmin);
  res.world_to_plate.setIdentity();
  res.world_to_plate.linear() = rot;
  res.world_to_plate.translation() = shift;

  res.size_x_mm = bmax.x() - bmin.x();
  res.size_y_mm = bmax.y() - bmin.y();
  res.thickness_mm = bmax.z() - bmin.z();

  // Extract Z coordinates of horizontal faces in the oriented frame.
  std::vector<double> rawZs;
  rawZs.push_back((mode == "none") ? bmin.z() : 0.0);
  rawZs.push_back((mode == "none") ? bmax.z() : res.thickness_mm);
  for (const auto& t : tris) {
    const Eigen::Vector3d tn = rot * t.normal;
    if (std::abs(tn.z()) > 0.99) {
      const double z0 = (rot * t.v0 + shift).z();
      const double z1 = (rot * t.v1 + shift).z();
      const double z2 = (rot * t.v2 + shift).z();
      rawZs.push_back((z0 + z1 + z2) / 3.0);
    }
  }
  std::sort(rawZs.begin(), rawZs.end());
  for (double z : rawZs) {
    if (res.horizontal_face_zs.empty() || z - res.horizontal_face_zs.back() > zToleranceMm) {
      res.horizontal_face_zs.push_back(z);
    } else {
      // Snap near extrema cleanly
      if (std::abs(z - rawZs.front()) <= zToleranceMm) {
        res.horizontal_face_zs.back() = rawZs.front();
      } else if (std::abs(z - rawZs.back()) <= zToleranceMm) {
        res.horizontal_face_zs.back() = rawZs.back();
      }
    }
  }
  if (!res.horizontal_face_zs.empty()) {
    res.horizontal_face_zs.front() = (mode == "none") ? bmin.z() : 0.0;
    res.horizontal_face_zs.back() = (mode == "none") ? bmax.z() : res.thickness_mm;
  }
  return res;
}

// Clipper2 helpers operating at one uniform scale_bits across the plate.

Clipper2Lib::Paths64 runClip(const Clipper2Lib::Paths64& subject, const Clipper2Lib::Paths64& clip,
                             Clipper2Lib::ClipType op)
{
  Clipper2Lib::Paths64 out;
  Clipper2Lib::Clipper64 clipper;
  clipper.PreserveCollinear(false);
  if (!subject.empty()) clipper.AddSubject(subject);
  if (!clip.empty()) clipper.AddClip(clip);
  clipper.Execute(op, Clipper2Lib::FillRule::NonZero, out);
  return out;
}

std::unique_ptr<Clipper2Lib::PolyTree64> executeToPolyTree(const Clipper2Lib::Paths64& subject,
                                                           const Clipper2Lib::Paths64& clip,
                                                           Clipper2Lib::ClipType op)
{
  auto tree = std::make_unique<Clipper2Lib::PolyTree64>();
  Clipper2Lib::Clipper64 clipper;
  clipper.PreserveCollinear(false);
  if (!subject.empty()) clipper.AddSubject(subject);
  if (!clip.empty()) clipper.AddClip(clip);
  clipper.Execute(op, Clipper2Lib::FillRule::NonZero, *tree);
  return tree;
}

Clipper2Lib::Paths64 inflatePathsMiter(const Clipper2Lib::Paths64& paths, double deltaMm, int scaleBits)
{
  if (paths.empty() || std::abs(deltaMm) < 1e-9) return paths;
  Clipper2Lib::ClipperOffset co(2.0, 1.0);
  co.AddPaths(paths, Clipper2Lib::JoinType::Miter, Clipper2Lib::EndType::Polygon);
  Clipper2Lib::Paths64 out;
  co.Execute(std::ldexp(deltaMm, scaleBits), out);
  return out;
}

double pathsAreaMm2(const Clipper2Lib::Paths64& paths, int scaleBits)
{
  const double invScale = std::ldexp(1.0, -scaleBits);
  return Clipper2Lib::Area(paths) * invScale * invScale;
}

double pathAreaMm2(const Clipper2Lib::Path64& path, int scaleBits)
{
  const double invScale = std::ldexp(1.0, -scaleBits);
  return Clipper2Lib::Area(path) * invScale * invScale;
}

Clipper2Lib::Path64 makeDiskPath(const Eigen::Vector2d& centerMm, double radiusMm, int scaleBits,
                                 int segments = 24)
{
  const double scale = std::ldexp(1.0, scaleBits);
  Clipper2Lib::Path64 disk;
  disk.reserve(static_cast<size_t>(segments));
  for (int i = 0; i < segments; ++i) {
    const double a = (2.0 * PI_VAL * i) / static_cast<double>(segments);
    const double px = centerMm.x() + radiusMm * std::cos(a);
    const double py = centerMm.y() + radiusMm * std::sin(a);
    disk.emplace_back(static_cast<int64_t>(std::llround(px * scale)),
                      static_cast<int64_t>(std::llround(py * scale)));
  }
  return disk;
}

size_t collectReliefDisksForPath(const Clipper2Lib::Path64& path, bool isCutoutPolygon,
                                 const CncPlateOptions& opts, int scaleBits,
                                 Clipper2Lib::Paths64& outDisks)
{
  if (path.size() < 3 || opts.tool_diameter_mm <= 0.0) return 0;

  const double scale = std::ldexp(1.0, scaleBits);
  const double invScale = std::ldexp(1.0, -scaleBits);
  const Clipper2Lib::Path64 simplified = Clipper2Lib::SimplifyPath(path, 0.005 * scale);
  const size_t n = simplified.size();
  if (n < 3) return 0;

  const double rTool = 0.5 * opts.tool_diameter_mm;
  const double rCircle = rTool + 0.02;  // Tiny radial clearance so CAM accepts cutter entry
  const double overcut = std::max(0.0, opts.relief_overcut_mm);
  const double minEdgeLenMm = std::min(rTool * 0.5, 2.0);
  const double cosMaxTurn = std::cos((180.0 - opts.min_turn_angle_deg) * PI_VAL / 180.0);
  const std::string mode = boost::algorithm::to_lower_copy(opts.corner_relief);

  size_t count = 0;
  for (size_t k = 0; k < n; ++k) {
    const auto& pPrevI = simplified[(k + n - 1) % n];
    const auto& pCurrI = simplified[k];
    const auto& pNextI = simplified[(k + 1) % n];

    const Eigen::Vector2d pPrev(pPrevI.x * invScale, pPrevI.y * invScale);
    const Eigen::Vector2d pCurr(pCurrI.x * invScale, pCurrI.y * invScale);
    const Eigen::Vector2d pNext(pNextI.x * invScale, pNextI.y * invScale);

    const Eigen::Vector2d e1 = pCurr - pPrev;
    const Eigen::Vector2d e2 = pNext - pCurr;
    const double len1 = e1.norm();
    const double len2 = e2.norm();
    if (len1 < minEdgeLenMm || len2 < minEdgeLenMm) continue;

    const Eigen::Vector2d u1 = e1 / len1;
    const Eigen::Vector2d u2 = e2 / len2;

    // In Clipper2 orientation (interior on LEFT):
    // - Cutout polygons have cutter void on the LEFT -> concave trapped corner has cross(u1, u2) > 0.
    // - Material polygons have material on the LEFT -> concave notch / hole corner has cross(u1, u2) <
    // 0.
    const double cross = u1.x() * u2.y() - u1.y() * u2.x();
    const bool isTrapped = isCutoutPolygon ? (cross > 1e-6) : (cross < -1e-6);
    if (!isTrapped) continue;

    // Exterior turn angle >= min_turn_angle_deg means (-u1 . u2) >= cos(180 - min_turn_angle_deg)
    const double interiorCos = std::clamp((-u1).dot(u2), -1.0, 1.0);
    if (interiorCos < cosMaxTurn) continue;

    // Direction pointing into material at the corner along angle bisector.
    // (For both cutout CCW/CW and material CCW/CW, let's compute the outward-from-void bisector!)
    // Actually: at a trapped corner:
    // - Cutout corner has void on LEFT: left normals of u1 and u2 point INTO void, so u1 - u2 points
    // INTO material, and u2 - u1 points INTO void!
    //   Wait: check p1=(20,0), u1=(1,0), u2=(0,1): u1 - u2 = (1,-1) points INTO material, -(u1-u2) =
    //   (-1,1) points INTO void!
    // - Material corner (void on RIGHT): right normals point INTO void! Check L-bracket notch at
    // (50,50):
    //   u1=(-1,0), u2=(0,1): u1 - u2 = (-1,-1) points INTO material, -(u1-u2) = (+1,+1) points INTO
    //   void!
    // Both cases have the IDENTICAL formula for b (into material) and -b (into void)!
    Eigen::Vector2d bVec = u1 - u2;
    const double bNorm = bVec.norm();
    if (bNorm < 1e-9) continue;
    const Eigen::Vector2d b = bVec / bNorm;  // Points into material
    const Eigen::Vector2d intoVoid = -b;     // Points into cutter void

    Eigen::Vector2d center;
    if (mode == "tbone") {
      const Eigen::Vector2d eLong = (len1 >= len2) ? (-u1) : u2;
      Eigen::Vector2d nWall(-eLong.y(), eLong.x());
      if (nWall.dot(intoVoid) < 0.0) nWall = -nWall;
      center = pCurr + nWall * std::max(0.0, rCircle - overcut);
    } else {
      center = pCurr + intoVoid * std::max(0.0, rCircle - overcut);
    }

    outDisks.push_back(makeDiskPath(center, rCircle, scaleBits));
    ++count;
  }
  return count;
}

size_t applyCornerReliefs(Clipper2Lib::Paths64& regionPaths, bool isCutoutPolygon,
                          const CncPlateOptions& opts, int scaleBits)
{
  if (regionPaths.empty()) return 0;
  Clipper2Lib::Paths64 disks;
  size_t totalReliefs = 0;
  for (const auto& path : regionPaths) {
    totalReliefs += collectReliefDisksForPath(path, isCutoutPolygon, opts, scaleBits, disks);
  }
  if (!disks.empty()) {
    regionPaths =
      runClip(regionPaths, disks,
              isCutoutPolygon ? Clipper2Lib::ClipType::Union : Clipper2Lib::ClipType::Difference);
  }
  return totalReliefs;
}

Polygon2d pathsToPolygon2dRaw(const Clipper2Lib::Paths64& paths, int scaleBits, bool forcePositive)
{
  Polygon2d poly;
  const double invScale = std::ldexp(1.0, -scaleBits);
  const double scale = std::ldexp(1.0, scaleBits);
  for (const auto& path : paths) {
    const auto cleaned = Clipper2Lib::SimplifyPath(path, 0.0005 * scale);
    if (cleaned.size() < 3) continue;
    Outline2d o;
    const bool pos = Clipper2Lib::IsPositive(cleaned);
    o.positive = forcePositive ? true : pos;
    o.vertices.reserve(cleaned.size());
    if (forcePositive && !pos) {
      for (auto it = cleaned.rbegin(); it != cleaned.rend(); ++it) {
        o.vertices.emplace_back(it->x * invScale, it->y * invScale);
      }
    } else {
      for (const auto& pt : cleaned) {
        o.vertices.emplace_back(pt.x * invScale, pt.y * invScale);
      }
    }
    poly.addOutline(std::move(o));
  }
  poly.setSanitized(true);
  return poly;
}

struct HoleDetection {
  double diameter_mm = 0.0;
  double cx_mm = 0.0;
  double cy_mm = 0.0;
};

std::optional<HoleDetection> classifyCircularHole(const Outline2d& o)
{
  const size_t n = o.vertices.size();
  if (n < 8) return std::nullopt;

  // Perimeter-weighted or vertex centroid
  Eigen::Vector2d center = Eigen::Vector2d::Zero();
  double perim = 0.0;
  double signedArea = 0.0;
  for (size_t i = 0; i < n; ++i) {
    const Eigen::Vector2d& a = o.vertices[i];
    const Eigen::Vector2d& b = o.vertices[(i + 1) % n];
    const double segLen = (b - a).norm();
    perim += segLen;
    center += segLen * 0.5 * (a + b);
    signedArea += a.x() * b.y() - b.x() * a.y();
  }
  if (perim <= 1e-6) return std::nullopt;
  center /= perim;
  const double polyArea = 0.5 * std::abs(signedArea);

  double rSum = 0.0;
  double rMin = std::numeric_limits<double>::max();
  double rMax = 0.0;
  for (const auto& pt : o.vertices) {
    const double r = (pt - center).norm();
    rSum += r;
    rMin = std::min(rMin, r);
    rMax = std::max(rMax, r);
  }
  const double rMean = rSum / static_cast<double>(n);
  if (rMean <= 1e-4) return std::nullopt;
  if ((rMax - rMin) / rMean > 0.03) return std::nullopt;

  const double expectedArea = PI_VAL * rMean * rMean;
  if (std::abs(polyArea - expectedArea) / expectedArea > 0.05) return std::nullopt;

  return HoleDetection{2.0 * rMean, center.x(), center.y()};
}

double polygon2dAreaFast(const Polygon2d& poly)
{
  double total = 0.0;
  for (const auto& o : poly.outlines()) {
    const size_t n = o.vertices.size();
    if (n < 3) continue;
    double sa = 0.0;
    for (size_t i = 0; i < n; ++i) {
      const auto& a = o.vertices[i];
      const auto& b = o.vertices[(i + 1) % n];
      sa += a[0] * b[1] - b[0] * a[1];
    }
    total += 0.5 * sa;
  }
  return std::abs(total);
}

const char *aciColorToHex(int aci)
{
  switch (aci) {
  case 1:  return "#dc2626";  // red (BACK_POCKET)
  case 2:  return "#ca8a04";  // amber/yellow
  case 3:  return "#16a34a";  // green (THROUGH_HOLES)
  case 4:  return "#0891b2";  // cyan
  case 5:  return "#2563eb";  // blue (POCKET)
  case 6:  return "#9333ea";  // magenta
  default: return "#111827";  // dark ink (OUTLINE)
  }
}

bool writeSvgPreview(const std::vector<DxfLayer>& layers, const fs::path& svgPath, bool unitsInches)
{
  double xMin = std::numeric_limits<double>::max();
  double yMin = std::numeric_limits<double>::max();
  double xMax = std::numeric_limits<double>::lowest();
  double yMax = std::numeric_limits<double>::lowest();
  bool hasVerts = false;

  for (const auto& layer : layers) {
    for (const auto& o : layer.geometry.outlines()) {
      for (const auto& p : o.vertices) {
        hasVerts = true;
        xMin = std::min(xMin, p[0]);
        xMax = std::max(xMax, p[0]);
        yMin = std::min(yMin, p[1]);
        yMax = std::max(yMax, p[1]);
      }
    }
  }
  if (!hasVerts) return false;

  const double spanX = std::max(xMax - xMin, unitsInches ? 0.1 : 1.0);
  const double spanY = std::max(yMax - yMin, unitsInches ? 0.1 : 1.0);
  const double maxSpan = std::max(spanX, spanY);
  const double pad = 0.05 * maxSpan;
  const double strokeW = std::max(0.003 * maxSpan, unitsInches ? 0.005 : 0.12);
  const char *unitSuffix = unitsInches ? "in" : "mm";

  std::ofstream ofs(svgPath, std::ios::binary);
  if (!ofs.is_open()) return false;

  ofs << std::fixed << std::setprecision(4);
  ofs << "<svg xmlns=\"http://www.w3.org/2000/svg\" "
      << "width=\"" << (spanX + 2.0 * pad) << unitSuffix << "\" "
      << "height=\"" << (spanY + 2.0 * pad) << unitSuffix << "\" "
      << "viewBox=\"" << (xMin - pad) << " " << (yMin - pad) << " " << (spanX + 2.0 * pad) << " "
      << (spanY + 2.0 * pad) << "\">\n";
  ofs << "  <rect x=\"" << (xMin - pad) << "\" y=\"" << (yMin - pad) << "\" width=\""
      << (spanX + 2.0 * pad) << "\" height=\"" << (spanY + 2.0 * pad) << "\" fill=\"#ffffff\"/>\n";

  for (const auto& layer : layers) {
    if (layer.geometry.outlines().empty()) continue;
    ofs << "  <g id=\"" << layer.name << "\" stroke=\"" << aciColorToHex(layer.aci_color)
        << "\" stroke-width=\"" << strokeW << "\" fill=\"none\" stroke-linejoin=\"round\">\n";
    for (const auto& o : layer.geometry.outlines()) {
      if (o.vertices.size() < 2) continue;
      ofs << "    <path d=\"";
      for (size_t i = 0; i < o.vertices.size(); ++i) {
        const double x = o.vertices[i][0];
        const double yFlipped = (yMin + yMax) - o.vertices[i][1];
        ofs << (i == 0 ? "M " : " L ") << x << " " << yFlipped;
      }
      if (o.vertices.size() >= 3) ofs << " Z";
      ofs << "\"/>\n";
    }
    ofs << "  </g>\n";
  }

  ofs << "</svg>\n";
  return ofs.good();
}

template <typename CollectorFn>
void traversePositiveComponents(const Clipper2Lib::PolyPath64& node,
                                const CollectorFn& onPositiveComponent)
{
  if (!node.IsHole() && node.Polygon().size() >= 3) {
    Clipper2Lib::Paths64 comp;
    comp.push_back(node.Polygon());
    for (const auto& child : node) {
      if (child->IsHole() && child->Polygon().size() >= 3) {
        comp.push_back(child->Polygon());
      }
    }
    onPositiveComponent(comp);
  }
  for (const auto& child : node) {
    if (child->IsHole()) {
      for (const auto& grandChild : *child) {
        traversePositiveComponents(*grandChild, onPositiveComponent);
      }
    }
  }
}

bool isDefaultCncProcess(const std::string& rawProcess)
{
  const std::string p = boost::algorithm::to_lower_copy(rawProcess);
  return p == "cnc" || p == "laser" || p == "waterjet" || p == "router" || p == "mill" || p == "sheet" ||
         p == "plate" || p == "cnc-router" || p == "cnc_router" || p == "laser-cut" ||
         p == "waterjet-cut";
}

}  // namespace

CncPlateExportResult exportSingleCncPlate(const std::shared_ptr<const Geometry>& geom,
                                          const std::string& plate_name, const fs::path& out_dxf_path,
                                          const CncPlateOptions& opts,
                                          std::optional<double> declared_thickness_mm)
{
  CncPlateExportResult result;
  if (!geom || geom->isEmpty()) {
    result.error = "Geometry is empty";
    return result;
  }
  if (geom->getDimension() != 3) {
    result.error = "export_cnc_plates requires 3D solid plate geometry";
    return result;
  }

  const std::string reliefMode = boost::algorithm::to_lower_copy(opts.corner_relief);
  if (reliefMode != "none" && reliefMode != "dogbone" && reliefMode != "tbone") {
    result.error = "corner_relief must be 'none', 'dogbone', or 'tbone'";
    return result;
  }
  if (reliefMode != "none" && opts.tool_diameter_mm <= 0.0) {
    result.error = "tool_diameter_mm (or tool_diameter_in) must be > 0 when corner_relief is enabled";
    return result;
  }
  const std::string reliefLayers = boost::algorithm::to_lower_copy(opts.relief_layers);
  if (reliefLayers != "all" && reliefLayers != "inner" && reliefLayers != "pockets" &&
      reliefLayers != "holes") {
    result.error = "relief_layers must be 'all', 'inner', 'pockets', or 'holes'";
    return result;
  }
  const std::string units = boost::algorithm::to_lower_copy(opts.units);
  if (units != "mm" && units != "in") {
    result.error = "units must be 'mm' or 'in'";
    return result;
  }

#ifndef ENABLE_MANIFOLD
  (void)plate_name;
  (void)out_dxf_path;
  (void)declared_thickness_mm;
  result.error = "CNC plate export requires OpenSCAD built with Manifold support";
  return result;
#else
  const auto ps = PolySetUtils::getGeometryAsPolySet(geom);
  if (!ps || ps->isEmpty()) {
    result.error = "Failed to extract mesh polygons from geometry";
    return result;
  }

  auto maniPtr = ManifoldUtils::createManifoldFromGeometry(geom);
  if (!maniPtr || maniPtr->isEmpty() || !maniPtr->isManifold()) {
    maniPtr = ManifoldUtils::createManifoldFromPolySet(*ps);
  }
  if (!maniPtr || maniPtr->isEmpty() || !maniPtr->isManifold()) {
    result.error = "Plate geometry could not be converted to a valid Manifold mesh for slicing";
    return result;
  }

  const OrientedPlate oriented = computePlateOrientation(*ps, opts.orient, opts.z_tolerance_mm);
  if (oriented.thickness_mm <= opts.z_tolerance_mm || oriented.horizontal_face_zs.size() < 2) {
    result.error = "Oriented plate has insufficient Z thickness for slicing";
    return result;
  }

  std::vector<std::string> warnings;
  if (declared_thickness_mm && std::abs(oriented.thickness_mm - *declared_thickness_mm) > 0.2) {
    std::ostringstream w;
    w << std::fixed << std::setprecision(2) << "Measured plate thickness (" << oriented.thickness_mm
      << " mm) differs from declared part thickness (" << *declared_thickness_mm << " mm)";
    warnings.push_back(w.str());
  }

  ManifoldGeometry orientedMani(*maniPtr);
  orientedMani.transform(oriented.world_to_plate);
  const auto& manifoldObj = orientedMani.getManifold();

  const int scaleBits = ClipperUtils::scaleBitsFromPrecision(6);
  const double scale = std::ldexp(1.0, scaleBits);
  const double zMin = oriented.horizontal_face_zs.front();
  const double zMax = oriented.horizontal_face_zs.back();

  struct SliceInterval {
    double z_low = 0.0;
    double z_high = 0.0;
    Clipper2Lib::Paths64 solid;
  };
  std::vector<SliceInterval> slices;
  for (size_t i = 0; i + 1 < oriented.horizontal_face_zs.size(); ++i) {
    const double z0 = oriented.horizontal_face_zs[i];
    const double z1 = oriented.horizontal_face_zs[i + 1];
    if (z1 - z0 <= opts.z_tolerance_mm) continue;
    const double zMid = 0.5 * (z0 + z1);
    const auto poly2d = ManifoldUtils::polygonsToPolygon2d(manifoldObj.Slice(zMid));
    Clipper2Lib::Paths64 paths = ClipperUtils::fromPolygon2d(poly2d, scaleBits);
    paths = Clipper2Lib::PolyTreeToPaths64(*ClipperUtils::sanitize(paths));
    if (!paths.empty()) {
      slices.push_back({z0, z1, std::move(paths)});
    }
  }

  if (slices.empty()) {
    result.error = "No solid cross-section slices found in plate";
    return result;
  }

  // Overall 2D plate silhouette across all Z intervals.
  Clipper2Lib::Paths64 allUnion;
  {
    Clipper2Lib::Clipper64 clipper;
    clipper.PreserveCollinear(false);
    for (const auto& s : slices) {
      clipper.AddSubject(s.solid);
    }
    clipper.Execute(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, allUnion);
  }

  // Optional kerf compensation on full silhouette BEFORE splitting outline vs through-holes:
  // positive offset expands outer outline by +kerf/2 and shrinks internal holes by -kerf/2.
  Clipper2Lib::Paths64 compensatedUnion =
    (opts.kerf_mm > 0.0) ? inflatePathsMiter(allUnion, 0.5 * opts.kerf_mm, scaleBits) : allUnion;

  const auto unionTree = executeToPolyTree(compensatedUnion, {}, Clipper2Lib::ClipType::Union);
  Clipper2Lib::Paths64 outlinePaths;
  Clipper2Lib::Paths64 throughHolePaths;

  auto collectSilhouetteNode = [&](auto&& self, const Clipper2Lib::PolyPath64& node) -> void {
    const auto cleaned = Clipper2Lib::SimplifyPath(node.Polygon(), 0.0005 * scale);
    if (cleaned.size() >= 3) {
      if (!node.IsHole()) {
        outlinePaths.push_back(cleaned);
      } else {
        // Store through-holes as positive CCW cutout polygons so relief logic is uniform.
        Clipper2Lib::Path64 ccw = cleaned;
        if (!Clipper2Lib::IsPositive(ccw)) std::reverse(ccw.begin(), ccw.end());
        throughHolePaths.push_back(std::move(ccw));
      }
    }
    for (const auto& child : node) {
      self(self, *child);
    }
  };
  for (const auto& topNode : *unionTree) {
    collectSilhouetteNode(collectSilhouetteNode, *topNode);
  }

  // Compute material removed per slice interval vs overall silhouette.
  const size_t m = slices.size();
  std::vector<Clipper2Lib::Paths64> removed(m);
  for (size_t i = 0; i < m; ++i) {
    removed[i] = runClip(allUnion, slices[i].solid, Clipper2Lib::ClipType::Difference);
  }

  // Top-down monotonic accessibility: material open all the way down to interval i from zMax.
  std::vector<Clipper2Lib::Paths64> openDownTo(m);
  openDownTo[m - 1] = removed[m - 1];
  for (size_t i = m - 1; i-- > 0;) {
    openDownTo[i] = runClip(openDownTo[i + 1], removed[i], Clipper2Lib::ClipType::Intersection);
  }

  struct PocketLayerAccum {
    double depth_mm = 0.0;
    bool is_back = false;
    Clipper2Lib::Paths64 paths;
  };
  std::map<int64_t, PocketLayerAccum> topPocketsByDepthKey;
  Clipper2Lib::Paths64 allTopPocketArea;

  for (size_t i = m; i-- > 0;) {
    if (openDownTo[i].empty()) continue;
    const Clipper2Lib::Paths64 floorI =
      (i > 0) ? runClip(openDownTo[i], openDownTo[i - 1], Clipper2Lib::ClipType::Difference)
              : openDownTo[0];
    if (floorI.empty() || pathsAreaMm2(floorI, scaleBits) < opts.min_feature_area_mm2) continue;

    const auto openTree = executeToPolyTree(openDownTo[i], {}, Clipper2Lib::ClipType::Union);
    Clipper2Lib::Paths64 activeLayerPaths;
    for (const auto& node : *openTree) {
      traversePositiveComponents(*node, [&](const Clipper2Lib::Paths64& comp) {
        const Clipper2Lib::Paths64 floorHit = runClip(comp, floorI, Clipper2Lib::ClipType::Intersection);
        if (pathsAreaMm2(floorHit, scaleBits) >= opts.min_feature_area_mm2) {
          activeLayerPaths.insert(activeLayerPaths.end(), comp.begin(), comp.end());
        }
      });
    }

    if (!activeLayerPaths.empty()) {
      const double depthMm = zMax - slices[i].z_low;
      const int64_t key = static_cast<int64_t>(std::llround(depthMm * 100.0));
      auto& acc = topPocketsByDepthKey[key];
      acc.depth_mm = depthMm;
      acc.is_back = false;
      acc.paths = acc.paths.empty() ? activeLayerPaths
                                    : runClip(acc.paths, activeLayerPaths, Clipper2Lib::ClipType::Union);
      allTopPocketArea = allTopPocketArea.empty()
                           ? activeLayerPaths
                           : runClip(allTopPocketArea, activeLayerPaths, Clipper2Lib::ClipType::Union);
    }
  }

  // Bottom-up accessibility to catch two-sided pockets or undercuts.
  std::vector<Clipper2Lib::Paths64> openUpTo(m);
  openUpTo[0] = removed[0];
  for (size_t i = 1; i < m; ++i) {
    openUpTo[i] = runClip(openUpTo[i - 1], removed[i], Clipper2Lib::ClipType::Intersection);
  }

  std::map<int64_t, PocketLayerAccum> backPocketsByDepthKey;
  Clipper2Lib::Paths64 allBackPocketArea;
  for (size_t i = 0; i < m; ++i) {
    const Clipper2Lib::Paths64 backOnly =
      allTopPocketArea.empty()
        ? openUpTo[i]
        : runClip(openUpTo[i], allTopPocketArea, Clipper2Lib::ClipType::Difference);
    if (backOnly.empty()) continue;
    const Clipper2Lib::Paths64 nextBack =
      (i + 1 < m) ? (allTopPocketArea.empty()
                       ? openUpTo[i + 1]
                       : runClip(openUpTo[i + 1], allTopPocketArea, Clipper2Lib::ClipType::Difference))
                  : Clipper2Lib::Paths64{};
    const Clipper2Lib::Paths64 floorI =
      nextBack.empty() ? backOnly : runClip(backOnly, nextBack, Clipper2Lib::ClipType::Difference);
    if (floorI.empty() || pathsAreaMm2(floorI, scaleBits) < opts.min_feature_area_mm2) continue;

    const auto backTree = executeToPolyTree(backOnly, {}, Clipper2Lib::ClipType::Union);
    Clipper2Lib::Paths64 activeLayerPaths;
    for (const auto& node : *backTree) {
      traversePositiveComponents(*node, [&](const Clipper2Lib::Paths64& comp) {
        const Clipper2Lib::Paths64 floorHit = runClip(comp, floorI, Clipper2Lib::ClipType::Intersection);
        if (pathsAreaMm2(floorHit, scaleBits) >= opts.min_feature_area_mm2) {
          activeLayerPaths.insert(activeLayerPaths.end(), comp.begin(), comp.end());
        }
      });
    }
    if (!activeLayerPaths.empty()) {
      const double depthMm = slices[i].z_high - zMin;
      const int64_t key = static_cast<int64_t>(std::llround(depthMm * 100.0));
      auto& acc = backPocketsByDepthKey[key];
      acc.depth_mm = depthMm;
      acc.is_back = true;
      acc.paths = acc.paths.empty() ? activeLayerPaths
                                    : runClip(acc.paths, activeLayerPaths, Clipper2Lib::ClipType::Union);
      allBackPocketArea = allBackPocketArea.empty()
                            ? activeLayerPaths
                            : runClip(allBackPocketArea, activeLayerPaths, Clipper2Lib::ClipType::Union);
    }
  }

  // Warn about bottom-side pockets or true internal undercuts.
  bool hasUndercut = false;
  for (size_t i = 0; i < m; ++i) {
    Clipper2Lib::Paths64 accounted = openDownTo[i];
    if (!allBackPocketArea.empty()) {
      accounted = accounted.empty()
                    ? allBackPocketArea
                    : runClip(accounted, allBackPocketArea, Clipper2Lib::ClipType::Union);
    }
    const Clipper2Lib::Paths64 unreached =
      accounted.empty() ? removed[i] : runClip(removed[i], accounted, Clipper2Lib::ClipType::Difference);
    if (pathsAreaMm2(unreached, scaleBits) >= opts.min_feature_area_mm2) {
      hasUndercut = true;
      break;
    }
  }
  if (!backPocketsByDepthKey.empty() || hasUndercut) {
    warnings.push_back(
      "Bottom-side pocket or undercut detected; requires 2-sided machining or fixture flip");
  }

  // Kerf compensation on pocket cutouts (shrink pocket cutout by kerf/2 so milled pocket stays nominal).
  if (opts.kerf_mm > 0.0) {
    for (auto& [k, acc] : topPocketsByDepthKey) {
      (void)k;
      acc.paths = inflatePathsMiter(acc.paths, -0.5 * opts.kerf_mm, scaleBits);
    }
    for (auto& [k, acc] : backPocketsByDepthKey) {
      (void)k;
      acc.paths = inflatePathsMiter(acc.paths, -0.5 * opts.kerf_mm, scaleBits);
    }
  }

  // Classify circular through-holes BEFORE dogbone reliefs alter hole corners.
  const Polygon2d rawHolesPoly = pathsToPolygon2dRaw(throughHolePaths, scaleBits, true);
  std::vector<HoleDetection> detectedHoles;
  for (const auto& o : rawHolesPoly.outlines()) {
    if (auto hd = classifyCircularHole(o)) {
      detectedHoles.push_back(*hd);
    }
  }

  // Group holes by diameter within 0.05 mm.
  struct HoleGroup {
    double diameter_mm = 0.0;
    size_t count = 0;
  };
  std::vector<HoleGroup> holeGroups;
  for (const auto& hd : detectedHoles) {
    bool merged = false;
    for (auto& g : holeGroups) {
      if (std::abs(g.diameter_mm - hd.diameter_mm) <= 0.05) {
        g.diameter_mm = (g.diameter_mm * static_cast<double>(g.count) + hd.diameter_mm) /
                        static_cast<double>(g.count + 1);
        ++g.count;
        merged = true;
        break;
      }
    }
    if (!merged) holeGroups.push_back({hd.diameter_mm, 1});
  }
  std::sort(holeGroups.begin(), holeGroups.end(),
            [](const HoleGroup& a, const HoleGroup& b) { return a.diameter_mm < b.diameter_mm; });

  if (opts.tool_diameter_mm > 0.0) {
    for (const auto& g : holeGroups) {
      if (g.diameter_mm < opts.tool_diameter_mm - 0.01) {
        std::ostringstream w;
        w << std::fixed << std::setprecision(2) << "Through-hole diameter " << g.diameter_mm
          << " mm (count " << g.count << ") is smaller than tool_diameter_mm (" << opts.tool_diameter_mm
          << " mm)";
        warnings.push_back(w.str());
      }
    }
  }

  // Apply dogbone / T-bone reliefs.
  size_t totalReliefCount = 0;
  if (reliefMode != "none") {
    if (reliefLayers == "all") {
      totalReliefCount += applyCornerReliefs(outlinePaths, false, opts, scaleBits);
    }
    if (reliefLayers == "all" || reliefLayers == "inner" || reliefLayers == "holes") {
      totalReliefCount += applyCornerReliefs(throughHolePaths, true, opts, scaleBits);
    }
    if (reliefLayers == "all" || reliefLayers == "inner" || reliefLayers == "pockets") {
      for (auto& [k, acc] : topPocketsByDepthKey) {
        (void)k;
        totalReliefCount += applyCornerReliefs(acc.paths, true, opts, scaleBits);
      }
      for (auto& [k, acc] : backPocketsByDepthKey) {
        (void)k;
        totalReliefCount += applyCornerReliefs(acc.paths, true, opts, scaleBits);
      }
    }
  }

  // Assemble ordered DXF layers (ACI 7=white/black outline, 3=green holes, 5/4/6/2 pockets, 1=red back).
  std::vector<DxfLayer> dxfLayers;
  if (!outlinePaths.empty()) {
    dxfLayers.push_back({"OUTLINE", 7, pathsToPolygon2dRaw(outlinePaths, scaleBits, true)});
  }
  if (!throughHolePaths.empty()) {
    dxfLayers.push_back({"THROUGH_HOLES", 3, pathsToPolygon2dRaw(throughHolePaths, scaleBits, true)});
  }

  static const int kPocketColors[4] = {5, 4, 6, 2};
  size_t pocketColorIdx = 0;
  const bool inInches = (units == "in");
  auto addPocketLayers = [&](const std::map<int64_t, PocketLayerAccum>& pocketMap, const char *prefix) {
    for (const auto& [k, acc] : pocketMap) {
      (void)k;
      if (acc.paths.empty() || pathsAreaMm2(acc.paths, scaleBits) < opts.min_feature_area_mm2) {
        continue;
      }
      const double labelVal = inInches ? (acc.depth_mm / MM_PER_INCH) : acc.depth_mm;
      const std::string lname =
        std::string(prefix) + formatDimLabel(labelVal) + (inInches ? "in" : "mm");
      const int aci = acc.is_back ? 1 : kPocketColors[pocketColorIdx++ % 4];
      dxfLayers.push_back({lname, aci, pathsToPolygon2dRaw(acc.paths, scaleBits, false)});
    }
  };
  addPocketLayers(topPocketsByDepthKey, "POCKET_");
  addPocketLayers(backPocketsByDepthKey, "BACK_POCKET_");

  if (dxfLayers.empty()) {
    result.error = "No 2D contours generated for plate";
    return result;
  }

  // Scale all output geometries if exporting in inches.
  if (inInches) {
    const Transform2d scaleIn(Eigen::Scaling(1.0 / MM_PER_INCH));
    for (auto& layer : dxfLayers) {
      layer.geometry.transform(scaleIn);
    }
  }

  std::error_code dirEc;
  if (!out_dxf_path.parent_path().empty()) {
    fs::create_directories(out_dxf_path.parent_path(), dirEc);
    if (dirEc) {
      result.error = "Failed to create output directory: " + dirEc.message();
      return result;
    }
  }

  std::ofstream dxfOut(out_dxf_path, std::ios::binary);
  if (!dxfOut.is_open()) {
    result.error = "Failed to open DXF output file: " + out_dxf_path.generic_string();
    return result;
  }
  export_dxf_layered(dxfLayers, dxfOut, inInches);
  dxfOut.flush();
  if (!dxfOut.good()) {
    result.error = "Failed while writing DXF output file: " + out_dxf_path.generic_string();
    return result;
  }

  std::string svgPathStr;
  if (opts.export_svg) {
    fs::path svgPath = out_dxf_path;
    svgPath.replace_extension(".svg");
    if (writeSvgPreview(dxfLayers, svgPath, inInches)) {
      svgPathStr = svgPath.generic_string();
    }
  }

  nlohmann::json layerSummaries = nlohmann::json::array();
  for (const auto& layer : dxfLayers) {
    const double areaUnit = polygon2dAreaFast(layer.geometry);
    const double areaMm2 = inInches ? (areaUnit * MM_PER_INCH * MM_PER_INCH) : areaUnit;
    layerSummaries.push_back({
      {"name", layer.name},
      {"aci_color", layer.aci_color},
      {"contour_count", layer.geometry.outlines().size()},
      {"area_mm2", areaMm2},
    });
  }

  nlohmann::json holesJson = nlohmann::json::array();
  for (const auto& g : holeGroups) {
    holesJson.push_back({
      {"diameter_mm", g.diameter_mm},
      {"diameter_in", g.diameter_mm / MM_PER_INCH},
      {"count", g.count},
    });
  }

  result.ok = true;
  result.dxf_path = out_dxf_path.generic_string();
  result.svg_path = svgPathStr;
  result.layers = std::move(dxfLayers);
  result.report = {
    {"plate_name", plate_name},
    {"ok", true},
    {"dxf_path", result.dxf_path},
    {"svg_path", svgPathStr.empty() ? nlohmann::json(nullptr) : nlohmann::json(svgPathStr)},
    {"units", units},
    {"size_2d_mm", {oriented.size_x_mm, oriented.size_y_mm}},
    {"size_2d_in", {oriented.size_x_mm / MM_PER_INCH, oriented.size_y_mm / MM_PER_INCH}},
    {"thickness_mm", oriented.thickness_mm},
    {"thickness_in", oriented.thickness_mm / MM_PER_INCH},
    {"flipped_for_pockets", oriented.flipped_for_pockets},
    {"z_slice_count", slices.size()},
    {"layers", std::move(layerSummaries)},
    {"detected_holes", std::move(holesJson)},
    {"relief_mode", reliefMode},
    {"relief_count", totalReliefCount},
    {"kerf_mm", opts.kerf_mm},
    {"warnings", std::move(warnings)},
  };
  return result;
#endif
}

nlohmann::json exportCncPlates(const ExtractedParts& parts,
                               const std::shared_ptr<const Geometry>& root_geom,
                               const fs::path& base_dir, const std::string& source_name,
                               const nlohmann::json& options)
{
  CncPlateOptions opts;
  if (options.contains("orient") && options["orient"].is_string()) {
    opts.orient = options["orient"].get<std::string>();
  }
  if (options.contains("units") && options["units"].is_string()) {
    opts.units = options["units"].get<std::string>();
  }
  if (options.contains("tool_diameter_mm") && options["tool_diameter_mm"].is_number()) {
    opts.tool_diameter_mm = options["tool_diameter_mm"].get<double>();
  } else if (options.contains("tool_diameter_in") && options["tool_diameter_in"].is_number()) {
    opts.tool_diameter_mm = options["tool_diameter_in"].get<double>() * MM_PER_INCH;
  }
  if (options.contains("corner_relief") && options["corner_relief"].is_string()) {
    opts.corner_relief = options["corner_relief"].get<std::string>();
  }
  if (options.contains("relief_overcut_mm") && options["relief_overcut_mm"].is_number()) {
    opts.relief_overcut_mm = options["relief_overcut_mm"].get<double>();
  }
  if (options.contains("relief_layers") && options["relief_layers"].is_string()) {
    opts.relief_layers = options["relief_layers"].get<std::string>();
  }
  if (options.contains("kerf_mm") && options["kerf_mm"].is_number()) {
    opts.kerf_mm = options["kerf_mm"].get<double>();
  } else if (options.contains("kerf_in") && options["kerf_in"].is_number()) {
    opts.kerf_mm = options["kerf_in"].get<double>() * MM_PER_INCH;
  }
  if (options.contains("min_turn_angle_deg") && options["min_turn_angle_deg"].is_number()) {
    opts.min_turn_angle_deg = options["min_turn_angle_deg"].get<double>();
  }
  if (options.contains("z_tolerance_mm") && options["z_tolerance_mm"].is_number()) {
    opts.z_tolerance_mm = std::max(1e-4, options["z_tolerance_mm"].get<double>());
  }
  if (options.contains("min_feature_area_mm2") && options["min_feature_area_mm2"].is_number()) {
    opts.min_feature_area_mm2 = std::max(1e-4, options["min_feature_area_mm2"].get<double>());
  }
  opts.export_svg = options.value("export_svg", false);

  const std::string prefix = options.value("prefix", std::string(""));
  const bool includeAllParts = options.value("include_all_parts", false);
  const std::string processFilter =
    options.contains("process") && options["process"].is_string()
      ? boost::algorithm::to_lower_copy(options["process"].get<std::string>())
      : "";

  std::unordered_set<std::string> partFilter;
  if (options.contains("parts") && options["parts"].is_array()) {
    for (const auto& p : options["parts"]) {
      if (p.is_string()) partFilter.insert(p.get<std::string>());
    }
  }

  fs::path outDir;
  if (options.contains("out_dir") && options["out_dir"].is_string() &&
      !options["out_dir"].get<std::string>().empty()) {
    const fs::path raw = fs::u8path(options["out_dir"].get<std::string>());
    outDir = raw.is_absolute() ? raw : fs_absolute(base_dir / raw);
  } else {
    outDir = fs::temp_directory_path() / "openscad-cnc";
  }
  std::error_code dirEc;
  fs::create_directories(outDir, dirEc);
  if (dirEc) {
    return {{"ok", false}, {"error", "Failed to create out_dir: " + dirEc.message()}};
  }

  nlohmann::json platesJson = nlohmann::json::array();
  std::vector<std::string> globalWarnings = parts.warnings;
  bool allOk = true;

  if (!parts.instances.empty()) {
    struct PlateGroup {
      const PartInstance *sample = nullptr;
      size_t quantity = 0;
    };
    std::map<std::string, PlateGroup> selected;
    for (const auto& inst : parts.instances) {
      if (inst.is_background) continue;
      if (!partFilter.empty()) {
        if (partFilter.count(inst.part_name) == 0) continue;
      } else if (!processFilter.empty()) {
        if (boost::algorithm::to_lower_copy(inst.process) != processFilter) continue;
      } else if (!includeAllParts) {
        if (!isDefaultCncProcess(inst.process)) continue;
      }
      auto& grp = selected[inst.part_name];
      if (!grp.sample) grp.sample = &inst;
      ++grp.quantity;
    }

    if (selected.empty()) {
      return {
        {"ok", false},
        {"error",
         "No matching CNC/sheet part() modules found (set process=\"cnc\" or include_all_parts=true)"},
      };
    }

    for (const auto& [name, grp] : selected) {
      const PartInstance *inst = grp.sample;
      const fs::path dxfPath = outDir / (prefix + sanitizeToken(name) + ".dxf");
      const auto res = exportSingleCncPlate(inst->local_geom, name, dxfPath, opts, inst->thickness_mm);
      if (res.ok) {
        nlohmann::json item = res.report;
        item["quantity"] = grp.quantity;
        item["material"] = !inst->canonical_material.empty() ? inst->canonical_material : inst->material;
        item["process"] = inst->process;
        item["part_number"] = inst->part_number;
        platesJson.push_back(std::move(item));
      } else {
        allOk = false;
        platesJson.push_back({
          {"plate_name", name},
          {"quantity", grp.quantity},
          {"ok", false},
          {"error", res.error},
        });
      }
    }
  } else {
    if (!root_geom || root_geom->isEmpty()) {
      return {{"ok", false}, {"error", "Model produced no geometry to export"}};
    }
    std::string plateName = "plate";
    if (!source_name.empty() && source_name != "<inline>") {
      const std::string stem = fs::u8path(source_name).stem().generic_string();
      if (!stem.empty()) plateName = stem;
    }
    const fs::path dxfPath = outDir / (prefix + sanitizeToken(plateName) + ".dxf");
    const auto res = exportSingleCncPlate(root_geom, plateName, dxfPath, opts, std::nullopt);
    if (res.ok) {
      nlohmann::json item = res.report;
      item["quantity"] = 1;
      platesJson.push_back(std::move(item));
    } else {
      allOk = false;
      platesJson.push_back({
        {"plate_name", plateName},
        {"quantity", 1},
        {"ok", false},
        {"error", res.error},
      });
    }
  }

  return {
    {"ok", allOk},
    {"count", platesJson.size()},
    {"units", boost::algorithm::to_lower_copy(opts.units)},
    {"out_dir", outDir.generic_string()},
    {"plates", std::move(platesJson)},
    {"warnings", std::move(globalWarnings)},
  };
}
