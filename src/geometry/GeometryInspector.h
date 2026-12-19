#pragma once

#include <Eigen/Core>
#include <memory>

#include "geometry/Geometry.h"
#include "json/json.hpp"

/*!
 * Inspect a Geometry (2D or 3D) and return structured JSON metrics:
 * bounding box (mm and inches), grounding (z_min == 0), triangle/vertex counts,
 * degenerate triangle count, Manifold validity, volume, surface area, exact
 * Center of Gravity, and decomposed component summaries.
 */
nlohmann::json inspectGeometry(const std::shared_ptr<const Geometry>& geom);

/*!
 * Trim a 3D geometry by a plane: keeps points satisfying dot(p, normal) >= offset.
 * Returns nullptr if the geometry is empty, 2D, Manifold is disabled, or normal is zero.
 */
std::shared_ptr<const Geometry> applySectionCut(const std::shared_ptr<const Geometry>& geom,
                                                const Eigen::Vector3d& normal, double offset);
