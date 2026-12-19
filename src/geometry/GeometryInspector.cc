#include "geometry/GeometryInspector.h"

#include <Eigen/Geometry>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "geometry/Geometry.h"
#include "geometry/PolySet.h"
#include "geometry/Polygon2d.h"
#include "geometry/linalg.h"
#ifdef ENABLE_MANIFOLD
#include <manifold/manifold.h>

#include "geometry/manifold/ManifoldGeometry.h"
#include "geometry/manifold/manifoldutils.h"
#endif

namespace {

constexpr double MM_PER_INCH = 25.4;
constexpr double MM3_PER_IN3 = 25.4 * 25.4 * 25.4;
constexpr double MM2_PER_IN2 = 25.4 * 25.4;
constexpr double GROUNDED_TOLERANCE_MM = 0.05;
constexpr double DEGENERATE_CROSS_SQ_EPS = 1e-24;
constexpr size_t MAX_COMPONENT_SUMMARIES = 32;

nlohmann::json bbox3dToJson(const BoundingBox& bb)
{
  const Vector3d minPt = bb.min();
  const Vector3d maxPt = bb.max();
  const Vector3d sz = maxPt - minPt;
  const Vector3d ctr = bb.center();
  return {
    {"min", {minPt.x(), minPt.y(), minPt.z()}},
    {"max", {maxPt.x(), maxPt.y(), maxPt.z()}},
    {"size", {sz.x(), sz.y(), sz.z()}},
    {"center", {ctr.x(), ctr.y(), ctr.z()}},
  };
}

nlohmann::json bbox2dToJson(const BoundingBox& bb)
{
  const Vector3d minPt = bb.min();
  const Vector3d maxPt = bb.max();
  const Vector3d sz = maxPt - minPt;
  const Vector3d ctr = bb.center();
  return {
    {"min", {minPt.x(), minPt.y()}},
    {"max", {maxPt.x(), maxPt.y()}},
    {"size", {sz.x(), sz.y()}},
    {"center", {ctr.x(), ctr.y()}},
  };
}

#ifdef ENABLE_MANIFOLD
struct MeshMassStats {
  size_t triangles = 0;
  size_t vertices = 0;
  size_t degenerateTriangles = 0;
  Eigen::Vector3d centerOfGravity = Eigen::Vector3d::Zero();
  bool hasValidCog = false;
};

MeshMassStats analyzeManifoldMesh(const manifold::Manifold& mani)
{
  MeshMassStats stats;
  const auto mesh = mani.GetMeshGL64();
  stats.triangles = mesh.NumTri();
  stats.vertices = mesh.NumVert();

  double totalVol6 = 0.0;
  Eigen::Vector3d weightedSum = Eigen::Vector3d::Zero();

  for (size_t i = 0; i < stats.triangles; ++i) {
    const auto tri = mesh.GetTriVerts(i);
    const auto mp0 = mesh.GetVertPos(tri[0]);
    const auto mp1 = mesh.GetVertPos(tri[1]);
    const auto mp2 = mesh.GetVertPos(tri[2]);
    const Eigen::Vector3d v0(mp0.x, mp0.y, mp0.z);
    const Eigen::Vector3d v1(mp1.x, mp1.y, mp1.z);
    const Eigen::Vector3d v2(mp2.x, mp2.y, mp2.z);

    const Eigen::Vector3d e1 = v1 - v0;
    const Eigen::Vector3d e2 = v2 - v0;
    if (e1.cross(e2).squaredNorm() <= DEGENERATE_CROSS_SQ_EPS) {
      ++stats.degenerateTriangles;
    }

    const double vol6 = v0.dot(v1.cross(v2));
    totalVol6 += vol6;
    weightedSum += vol6 * (v0 + v1 + v2) * 0.25;
  }

  if (std::abs(totalVol6) > 1e-18) {
    stats.centerOfGravity = weightedSum / totalVol6;
    stats.hasValidCog = true;
  }
  return stats;
}
#endif  // ENABLE_MANIFOLD

size_t countPolySetDegenerateTriangles(const PolySet& ps)
{
  size_t degenerate = 0;
  for (const auto& poly : ps.indices) {
    if (poly.size() < 3) {
      ++degenerate;
      continue;
    }
    const Vector3d& v0 = ps.vertices[poly[0]];
    const Vector3d& v1 = ps.vertices[poly[1]];
    const Vector3d& v2 = ps.vertices[poly[2]];
    if ((v1 - v0).cross(v2 - v0).squaredNorm() <= DEGENERATE_CROSS_SQ_EPS) {
      ++degenerate;
    }
  }
  return degenerate;
}

std::string classifyGeometryType(const std::shared_ptr<const Geometry>& geom)
{
#ifdef ENABLE_MANIFOLD
  if (std::dynamic_pointer_cast<const ManifoldGeometry>(geom)) {
    return "manifold";
  }
#endif
  if (std::dynamic_pointer_cast<const GeometryList>(geom)) {
    return "geometry_list";
  }
  if (std::dynamic_pointer_cast<const Polygon2d>(geom)) {
    return "polygon2d";
  }
  if (std::dynamic_pointer_cast<const PolySet>(geom)) {
    return "polyset";
  }
  return "other";
}

}  // namespace

nlohmann::json inspectGeometry(const std::shared_ptr<const Geometry>& geom)
{
  if (!geom || geom->isEmpty()) {
    return {
      {"empty", true},
      {"dimension", 0},
      {"geometry_type", "empty"},
    };
  }

  const unsigned int dim = geom->getDimension();
  const std::string geomType = classifyGeometryType(geom);

  if (dim == 2) {
    if (const auto poly = std::dynamic_pointer_cast<const Polygon2d>(geom)) {
      const BoundingBox bb = poly->getBoundingBox();
      const Vector3d sz = bb.max() - bb.min();
      const double area = poly->area();
      return {
        {"empty", false},
        {"dimension", 2},
        {"geometry_type", geomType},
        {"bbox", bbox2dToJson(bb)},
        {"dimensions_inches", {sz.x() / MM_PER_INCH, sz.y() / MM_PER_INCH}},
        {"outlines", poly->outlines().size()},
        {"area_mm2", area},
        {"area_in2", area / MM2_PER_IN2},
      };
    }
  }

  const BoundingBox bb = geom->getBoundingBox();
  const Vector3d sz = bb.max() - bb.min();
  const double zMin = bb.min().z();

  nlohmann::json result = {
    {"empty", false},
    {"dimension", dim},
    {"geometry_type", geomType},
    {"bbox", bbox3dToJson(bb)},
    {"dimensions_inches", {sz.x() / MM_PER_INCH, sz.y() / MM_PER_INCH, sz.z() / MM_PER_INCH}},
    {"z_min", zMin},
    {"grounded", std::abs(zMin) <= GROUNDED_TOLERANCE_MM},
  };

  if (const auto ps = std::dynamic_pointer_cast<const PolySet>(geom)) {
    result["triangles"] = ps->numFacets();
    result["vertices"] = ps->vertices.size();
    result["degenerate_triangles"] = countPolySetDegenerateTriangles(*ps);
  }

#ifdef ENABLE_MANIFOLD
  if (dim == 3) {
    const auto maniGeom = ManifoldUtils::createManifoldFromGeometryFast(geom);
    if (maniGeom && !maniGeom->isEmpty()) {
      const auto& mani = maniGeom->getManifold();
      const auto meshStats = analyzeManifoldMesh(mani);
      const double volMm3 = mani.Volume();
      const double areaMm2 = mani.SurfaceArea();
      const Eigen::Vector3d cog = meshStats.hasValidCog ? meshStats.centerOfGravity : bb.center();

      result["triangles"] = meshStats.triangles;
      result["vertices"] = meshStats.vertices;
      result["degenerate_triangles"] = meshStats.degenerateTriangles;
      result["is_manifold"] = (mani.Status() == manifold::Manifold::Error::NoError);
      result["manifold_status"] = ManifoldUtils::statusToString(mani.Status());
      result["genus"] = mani.Genus();
      result["volume_mm3"] = volMm3;
      result["volume_in3"] = volMm3 / MM3_PER_IN3;
      result["surface_area_mm2"] = areaMm2;
      result["center_of_gravity"] = {cog.x(), cog.y(), cog.z()};

      const auto parts = mani.Decompose();
      result["component_count"] = parts.size();
      nlohmann::json componentsJson = nlohmann::json::array();
      const size_t limit = std::min(parts.size(), MAX_COMPONENT_SUMMARIES);
      for (size_t i = 0; i < limit; ++i) {
        const auto& part = parts[i];
        const auto partStats = analyzeManifoldMesh(part);
        const auto mbox = part.BoundingBox();
        BoundingBox pbb(Vector3d(mbox.min.x, mbox.min.y, mbox.min.z),
                        Vector3d(mbox.max.x, mbox.max.y, mbox.max.z));
        const Eigen::Vector3d pCog = partStats.hasValidCog ? partStats.centerOfGravity : pbb.center();
        componentsJson.push_back(nlohmann::json{
          {"index", i},
          {"bbox", bbox3dToJson(pbb)},
          {"volume_mm3", part.Volume()},
          {"center_of_gravity", {pCog.x(), pCog.y(), pCog.z()}},
        });
      }
      result["components"] = std::move(componentsJson);
    } else {
      result["is_manifold"] = false;
      result["manifold_status"] = "NotManifold";
      if (const auto ps = std::dynamic_pointer_cast<const PolySet>(geom)) {
        double areaMm2 = 0.0;
        for (const auto& poly : ps->indices) {
          if (poly.size() < 3) continue;
          const Vector3d& v0 = ps->vertices[poly[0]];
          for (size_t k = 1; k + 1 < poly.size(); ++k) {
            areaMm2 += 0.5 * (ps->vertices[poly[k]] - v0).cross(ps->vertices[poly[k + 1]] - v0).norm();
          }
        }
        result["surface_area_mm2"] = areaMm2;
      }
    }
  }
#endif  // ENABLE_MANIFOLD

  return result;
}

std::shared_ptr<const Geometry> applySectionCut(const std::shared_ptr<const Geometry>& geom,
                                                const Eigen::Vector3d& normal, double offset)
{
#ifdef ENABLE_MANIFOLD
  if (!geom || geom->isEmpty() || geom->getDimension() != 3) {
    return nullptr;
  }
  const double len = normal.norm();
  if (len <= 1e-12) {
    return nullptr;
  }
  const Eigen::Vector3d n = normal / len;
  const auto maniGeom = ManifoldUtils::createManifoldFromGeometry(geom);
  if (!maniGeom || maniGeom->isEmpty()) {
    return nullptr;
  }
  const auto trimmed = maniGeom->getManifold().TrimByPlane(manifold::vec3(n.x(), n.y(), n.z()), offset);
  return std::make_shared<ManifoldGeometry>(trimmed);
#else
  (void)geom;
  (void)normal;
  (void)offset;
  return nullptr;
#endif
}
