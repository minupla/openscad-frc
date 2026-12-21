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
 *
 *  Pure OpenCASCADE translation unit (kept free of OpenSCAD headers such as
 *  printutils.h whose global struct Message collides with OCCT class Message).
 */

#include "io/occt_step_bridge.h"

#ifdef ENABLE_OCCT

#include <Standard_Version.hxx>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#if OCC_VERSION_HEX >= 0x070800
#include <DESTEP_Parameters.hxx>
#endif
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Message_PrinterOStream.hxx>
#include <Poly_Triangulation.hxx>
#include <Quantity_Color.hxx>
#include <Quantity_ColorRGBA.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_StepModelType.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TColStd_SequenceOfAsciiString.hxx>
#include <TCollection_AsciiString.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_Label.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDocStd_Document.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Vertex.hxx>
#if OCC_VERSION_HEX >= 0x070800
#include <UnitsMethods_LengthUnit.hxx>
#endif
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <queue>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

namespace {

std::string toLowerAscii(std::string s)
{
  for (char& ch : s) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

bool containsCaseInsensitive(const std::string& haystack, const std::string& needleLower)
{
  if (needleLower.empty()) return true;
  return toLowerAscii(haystack).find(needleLower) != std::string::npos;
}

struct GridVertexKey {
  int64_t x, y, z;
  bool operator==(const GridVertexKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct GridVertexHash {
  size_t operator()(const GridVertexKey& k) const noexcept
  {
    uint64_t h = static_cast<uint64_t>(k.x) * 73856093ULL;
    h ^= static_cast<uint64_t>(k.y) * 19349663ULL;
    h ^= static_cast<uint64_t>(k.z) * 83492791ULL;
    h ^= (h >> 33);
    return static_cast<size_t>(h);
  }
};

struct UndirEdgeKey {
  int u, v;
  UndirEdgeKey(int a, int b) : u(std::min(a, b)), v(std::max(a, b)) {}
  bool operator==(const UndirEdgeKey& o) const noexcept { return u == o.u && v == o.v; }
};

struct UndirEdgeHash {
  size_t operator()(const UndirEdgeKey& k) const noexcept
  {
    return (static_cast<size_t>(static_cast<uint32_t>(k.u)) << 32) |
           static_cast<size_t>(static_cast<uint32_t>(k.v));
  }
};

struct StepMeshInstance {
  std::string name;
  std::string path;
  TopoDS_Shape base_shape;
  TopLoc_Location location;
  std::optional<std::array<float, 4>> color;
};

std::string getLabelName(const TDF_Label& lbl)
{
  Handle(TDataStd_Name) nameAttr;
  if (lbl.FindAttribute(TDataStd_Name::GetID(), nameAttr)) {
    TCollection_AsciiString ascii(nameAttr->Get());
    return ascii.ToCString();
  }
  return "";
}

std::array<float, 4> toColorArr(const Quantity_ColorRGBA& rgba)
{
  Standard_Real r = 1.0, g = 1.0, b = 1.0;
  rgba.GetRGB().Values(r, g, b, Quantity_TOC_sRGB);
  return {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b),
          static_cast<float>(rgba.Alpha())};
}

std::optional<std::array<float, 4>> getLabelColor(const Handle(XCAFDoc_ColorTool) & colorTool,
                                                  const TDF_Label& lbl)
{
  if (colorTool.IsNull()) return std::nullopt;
  Quantity_ColorRGBA rgba;
  if (colorTool->GetColor(lbl, XCAFDoc_ColorSurf, rgba) ||
      colorTool->GetColor(lbl, XCAFDoc_ColorGen, rgba) ||
      colorTool->GetColor(lbl, XCAFDoc_ColorCurv, rgba)) {
    return toColorArr(rgba);
  }
  return std::nullopt;
}

std::optional<std::array<float, 4>> getShapeColor(const Handle(XCAFDoc_ColorTool) & colorTool,
                                                  const TopoDS_Shape& shape)
{
  if (colorTool.IsNull()) return std::nullopt;
  Quantity_ColorRGBA rgba;
  if (colorTool->GetColor(shape, XCAFDoc_ColorSurf, rgba) ||
      colorTool->GetColor(shape, XCAFDoc_ColorGen, rgba) ||
      colorTool->GetColor(shape, XCAFDoc_ColorCurv, rgba)) {
    return toColorArr(rgba);
  }
  return std::nullopt;
}

void collectStepInstances(const Handle(XCAFDoc_ShapeTool) & shapeTool,
                          const Handle(XCAFDoc_ColorTool) & colorTool, const TDF_Label& lbl,
                          const TopLoc_Location& parentLoc, const std::string& parentPath,
                          const std::optional<std::array<float, 4>>& parentColor,
                          const std::string& filterLower, int depth,
                          std::vector<StepMeshInstance>& outInstances,
                          std::vector<OcctStepMeshResult::ComponentInfo>& outComps)
{
  if (depth > 48) return;

  TDF_Label refLbl = lbl;
  if (shapeTool->IsReference(lbl)) {
    TDF_Label referred;
    if (shapeTool->GetReferredShape(lbl, referred)) {
      refLbl = referred;
    }
  }

  std::string localName = getLabelName(lbl);
  if (localName.empty()) localName = getLabelName(refLbl);
  if (localName.empty()) localName = "Part";

  const std::string fullPath = parentPath.empty() ? localName : (parentPath + "/" + localName);
  const TopLoc_Location accLoc = parentLoc * shapeTool->GetLocation(lbl);

  auto col = getLabelColor(colorTool, lbl);
  if (!col) col = getLabelColor(colorTool, refLbl);
  if (!col) col = parentColor;

  if (shapeTool->IsAssembly(refLbl)) {
    TDF_LabelSequence comps;
    shapeTool->GetComponents(refLbl, comps);
    if (comps.Length() > 0) {
      for (Standard_Integer i = 1; i <= comps.Length(); ++i) {
        collectStepInstances(shapeTool, colorTool, comps.Value(i), accLoc, fullPath, col, filterLower,
                             depth + 1, outInstances, outComps);
      }
      return;
    }
  }

  TopoDS_Shape baseShape = shapeTool->GetShape(refLbl);
  if (baseShape.IsNull()) baseShape = shapeTool->GetShape(lbl);
  if (baseShape.IsNull()) return;

  const bool matches = filterLower.empty() || containsCaseInsensitive(fullPath, filterLower) ||
                       containsCaseInsensitive(localName, filterLower);
  if (!matches) return;

  outComps.push_back({localName, fullPath});
  outInstances.push_back(StepMeshInstance{localName, fullPath, baseShape, accLoc, col});
}

int32_t internColor(OcctStepMeshResult& out, std::unordered_map<uint64_t, int32_t>& colorMap,
                    const std::array<float, 4>& c)
{
  const auto q = [](float v) -> uint64_t {
    return static_cast<uint64_t>(std::clamp(std::llround(v * 65535.0), 0LL, 65535LL));
  };
  const uint64_t key = (q(c[0]) << 48) | (q(c[1]) << 32) | (q(c[2]) << 16) | q(c[3]);
  auto [it, inserted] = colorMap.emplace(key, static_cast<int32_t>(out.colors.size()));
  if (inserted) {
    out.colors.push_back(c);
  }
  return it->second;
}

}  // namespace

OcctStepMeshResult occtReadStepFile(const std::string& filename, double linDefl, double angDefl,
                                    const std::string& filterLower)
{
  OcctStepMeshResult res;
  res.occt_version = OCC_VERSION_COMPLETE;

  std::ifstream ifs(fs::u8path(filename), std::ios::binary);
  if (!ifs.is_open()) {
    res.error = "Failed to open STEP file: " + filename;
    return res;
  }

  // Prevent OpenCASCADE from writing "Statistics on Transfer" banners to stdout,
  // which corrupts binary/JSON stdout streams (e.g. `-o -` export or stdio RPC servers).
  Message::DefaultMessenger()->RemovePrinters(STANDARD_TYPE(Message_PrinterOStream));
  Interface_Static::SetCVal("xstep.cascade.unit", "MM");

  Handle(XCAFApp_Application) app = XCAFApp_Application::GetApplication();
  Handle(TDocStd_Document) doc;
  app->NewDocument("MDTV-XCAF", doc);

  STEPCAFControl_Reader cafReader;
  cafReader.SetColorMode(Standard_True);
  cafReader.SetNameMode(Standard_True);
  cafReader.SetLayerMode(Standard_True);

#if OCC_VERSION_HEX >= 0x070700
  IFSelect_ReturnStatus status = cafReader.ReadStream(filename.c_str(), ifs);
#else
  ifs.close();
  IFSelect_ReturnStatus status = cafReader.ReadFile(filename.c_str());
#endif
  if (status != IFSelect_RetDone) {
    if (!doc.IsNull()) app->Close(doc);
    res.error = "Failed to parse STEP file: " + filename;
    return res;
  }

  TColStd_SequenceOfAsciiString unitLengths, unitAngles, unitSolidAngles;
  cafReader.ChangeReader().FileUnits(unitLengths, unitAngles, unitSolidAngles);
  for (Standard_Integer i = 1; i <= unitLengths.Length(); ++i) {
    res.source_length_units.emplace_back(unitLengths.Value(i).ToCString());
  }

#if OCC_VERSION_HEX >= 0x070600
  cafReader.ChangeReader().SetSystemLengthUnit(1.0);
#endif
  cafReader.Transfer(doc);

  Handle(XCAFDoc_ShapeTool) shapeTool = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
  Handle(XCAFDoc_ColorTool) colorTool = XCAFDoc_DocumentTool::ColorTool(doc->Main());

  TDF_LabelSequence freeLabels;
  shapeTool->GetFreeShapes(freeLabels);

  std::vector<StepMeshInstance> instances;
  for (Standard_Integer i = 1; i <= freeLabels.Length(); ++i) {
    collectStepInstances(shapeTool, colorTool, freeLabels.Value(i), TopLoc_Location(), "", std::nullopt,
                         filterLower, 0, instances, res.components);
  }

  if (instances.empty()) {
    STEPControl_Reader plainReader;
    Interface_Static::SetCVal("xstep.cascade.unit", "MM");
#if OCC_VERSION_HEX >= 0x070700
    ifs.clear();
    ifs.seekg(0, std::ios::beg);
    const IFSelect_ReturnStatus plainStatus = plainReader.ReadStream(filename.c_str(), ifs);
#else
    const IFSelect_ReturnStatus plainStatus = plainReader.ReadFile(filename.c_str());
#endif
    if (plainStatus == IFSelect_RetDone) {
#if OCC_VERSION_HEX >= 0x070600
      plainReader.SetSystemLengthUnit(1.0);
#endif
      plainReader.TransferRoots();
      const TopoDS_Shape one = plainReader.OneShape();
      if (!one.IsNull()) {
        std::string nm = fs::u8path(filename).stem().generic_string();
        if (filterLower.empty() || containsCaseInsensitive(nm, filterLower)) {
          instances.push_back({nm, nm, one, TopLoc_Location(), std::nullopt});
          res.components.push_back({nm, nm});
        }
      }
    }
  }

  std::unordered_map<GridVertexKey, int, GridVertexHash> vertMap;
  std::unordered_map<uint64_t, int32_t> colorMap;
  bool anyColored = false;

  auto internVertex = [&](const gp_Pnt& p) -> int {
    const double x = p.X();
    const double y = p.Y();
    const double z = p.Z();
    const GridVertexKey key{
      static_cast<int64_t>(std::llround(x * 1e5)),
      static_cast<int64_t>(std::llround(y * 1e5)),
      static_cast<int64_t>(std::llround(z * 1e5)),
    };
    auto [it, inserted] = vertMap.emplace(key, static_cast<int>(res.vertices.size()));
    if (inserted) {
      res.vertices.push_back({x, y, z});
    }
    return it->second;
  };

  for (const auto& inst : instances) {
    BRepMesh_IncrementalMesh mesher(inst.base_shape, linDefl, Standard_False, angDefl, Standard_True);
    (void)mesher;

    for (TopExp_Explorer exp(inst.base_shape, TopAbs_FACE); exp.More(); exp.Next()) {
      const TopoDS_Face face = TopoDS::Face(exp.Current());
      TopLoc_Location faceLoc;
      const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, faceLoc);
      if (tri.IsNull() || tri->NbTriangles() == 0) continue;

      const TopLoc_Location combinedLoc = inst.location * faceLoc;
      const gp_Trsf& trsf = combinedLoc.Transformation();
      bool flip = (face.Orientation() == TopAbs_REVERSED);
      if (trsf.IsNegative()) flip = !flip;

      auto faceColor = getShapeColor(colorTool, face);
      if (!faceColor) faceColor = inst.color;
      int32_t cidx = -1;
      if (faceColor) {
        anyColored = true;
        cidx = internColor(res, colorMap, *faceColor);
      }

      const int nbTris = tri->NbTriangles();
      for (int t = 1; t <= nbTris; ++t) {
        int n1 = 0, n2 = 0, n3 = 0;
        tri->Triangle(t).Get(n1, n2, n3);
        if (flip) std::swap(n2, n3);

        gp_Pnt p1 = tri->Node(n1);
        gp_Pnt p2 = tri->Node(n2);
        gp_Pnt p3 = tri->Node(n3);
        p1.Transform(trsf);
        p2.Transform(trsf);
        p3.Transform(trsf);

        const int i1 = internVertex(p1);
        const int i2 = internVertex(p2);
        const int i3 = internVertex(p3);
        if (i1 == i2 || i2 == i3 || i3 == i1) continue;

        res.triangles.push_back({i1, i2, i3});
        res.color_indices.push_back(cidx);
      }
    }
  }

  if (!anyColored) {
    res.colors.clear();
    res.color_indices.clear();
  }
  if (!doc.IsNull()) {
    app->Close(doc);
  }
  res.ok = true;
  return res;
}

OcctStepWriteResult occtWriteStepSolid(const std::vector<std::array<double, 3>>& vertices,
                                       const std::vector<std::array<int, 3>>& triangles,
                                       const std::string& productName)
{
  OcctStepWriteResult res;
  if (vertices.empty() || triangles.empty()) {
    res.error = "Cannot export empty tessellation to STEP";
    return res;
  }

  std::unordered_map<GridVertexKey, int, GridVertexHash> vertIndexMap;
  std::vector<TopoDS_Vertex> occtVerts;
  vertIndexMap.reserve(vertices.size());
  occtVerts.reserve(vertices.size());

  std::vector<int> rawToDedup(vertices.size(), -1);
  for (size_t i = 0; i < vertices.size(); ++i) {
    const auto& p = vertices[i];
    const GridVertexKey k{
      static_cast<int64_t>(std::llround(p[0] * 1e6)),
      static_cast<int64_t>(std::llround(p[1] * 1e6)),
      static_cast<int64_t>(std::llround(p[2] * 1e6)),
    };
    auto [it, inserted] = vertIndexMap.emplace(k, static_cast<int>(occtVerts.size()));
    if (inserted) {
      BRepBuilderAPI_MakeVertex mv(gp_Pnt(p[0], p[1], p[2]));
      occtVerts.push_back(mv.Vertex());
    }
    rawToDedup[i] = it->second;
  }

  struct TriRec {
    int a, b, c;
  };
  std::vector<TriRec> tris;
  tris.reserve(triangles.size());
  for (const auto& t : triangles) {
    const int a = rawToDedup[t[0]];
    const int b = rawToDedup[t[1]];
    const int c = rawToDedup[t[2]];
    if (a == b || b == c || c == a) continue;
    tris.push_back({a, b, c});
  }
  if (tris.empty()) {
    res.error = "No non-degenerate triangles to export to STEP";
    return res;
  }

  std::unordered_map<UndirEdgeKey, TopoDS_Edge, UndirEdgeHash> edgeCache;
  std::unordered_map<UndirEdgeKey, std::vector<size_t>, UndirEdgeHash> edgeToTris;
  edgeCache.reserve(tris.size() * 2);
  edgeToTris.reserve(tris.size() * 2);

  for (size_t ti = 0; ti < tris.size(); ++ti) {
    const TriRec& tr = tris[ti];
    const std::pair<int, int> pairs[3] = {{tr.a, tr.b}, {tr.b, tr.c}, {tr.c, tr.a}};
    for (const auto& [p0, p1] : pairs) {
      const UndirEdgeKey ek(p0, p1);
      edgeToTris[ek].push_back(ti);
      if (edgeCache.find(ek) == edgeCache.end()) {
        BRepBuilderAPI_MakeEdge me(occtVerts[ek.u], occtVerts[ek.v]);
        if (me.IsDone()) {
          edgeCache.emplace(ek, me.Edge());
        }
      }
    }
  }

  std::vector<bool> visited(tris.size(), false);
  BRep_Builder builder;
  TopoDS_Compound compound;
  builder.MakeCompound(compound);
  std::vector<TopoDS_Shape> components;

  for (size_t start = 0; start < tris.size(); ++start) {
    if (visited[start]) continue;
    std::vector<size_t> compTris;
    std::queue<size_t> q;
    visited[start] = true;
    q.push(start);
    while (!q.empty()) {
      const size_t cur = q.front();
      q.pop();
      compTris.push_back(cur);
      const TriRec& tr = tris[cur];
      const UndirEdgeKey eks[3] = {
        UndirEdgeKey(tr.a, tr.b),
        UndirEdgeKey(tr.b, tr.c),
        UndirEdgeKey(tr.c, tr.a),
      };
      for (const auto& ek : eks) {
        auto it = edgeToTris.find(ek);
        if (it == edgeToTris.end()) continue;
        for (size_t nb : it->second) {
          if (!visited[nb]) {
            visited[nb] = true;
            q.push(nb);
          }
        }
      }
    }

    bool allManifoldEdges = true;
    TopoDS_Shell shell;
    builder.MakeShell(shell);
    size_t addedFaces = 0;

    for (size_t ti : compTris) {
      const TriRec& tr = tris[ti];
      TopoDS_Wire wire;
      builder.MakeWire(wire);
      bool triOk = true;
      const std::pair<int, int> pairs[3] = {{tr.a, tr.b}, {tr.b, tr.c}, {tr.c, tr.a}};
      for (const auto& [p0, p1] : pairs) {
        const UndirEdgeKey ek(p0, p1);
        auto eIt = edgeCache.find(ek);
        if (eIt == edgeCache.end()) {
          triOk = false;
          break;
        }
        auto adjIt = edgeToTris.find(ek);
        if (adjIt == edgeToTris.end() || adjIt->second.size() != 2) {
          allManifoldEdges = false;
        }
        TopoDS_Edge e = eIt->second;
        if (p0 > p1) e.Reverse();
        builder.Add(wire, e);
      }
      if (!triOk) continue;

      BRepBuilderAPI_MakeFace mf(wire, Standard_True);
      if (mf.IsDone() && !mf.Face().IsNull()) {
        builder.Add(shell, mf.Face());
        ++addedFaces;
      } else {
        allManifoldEdges = false;
      }
    }

    if (addedFaces == 0) continue;

    TopoDS_Shape compShape = shell;
    double rawVol = 0.0;
    if (allManifoldEdges) {
      BRepBuilderAPI_MakeSolid ms(shell);
      if (ms.IsDone()) {
        TopoDS_Solid solid = ms.Solid();
        BRepLib::OrientClosedSolid(solid);
        GProp_GProps props;
        BRepGProp::VolumeProperties(solid, props);
        rawVol = std::abs(props.Mass());
        compShape = solid;
      }
    }

    if (compTris.size() <= 25000) {
      try {
        ShapeUpgrade_UnifySameDomain unifier(compShape, Standard_True, Standard_True, Standard_False);
        unifier.SetLinearTolerance(1e-4);
        unifier.SetAngularTolerance(1e-4);
        unifier.Build();
        const TopoDS_Shape& unified = unifier.Shape();
        if (!unified.IsNull() && BRepCheck_Analyzer(unified).IsValid()) {
          bool acceptUnified = true;
          if (rawVol > 1e-6) {
            GProp_GProps uProps;
            BRepGProp::VolumeProperties(unified, uProps);
            const double uVol = std::abs(uProps.Mass());
            if (std::abs(uVol - rawVol) > std::max(1e-3, rawVol * 1e-3)) {
              acceptUnified = false;
            }
          }
          if (acceptUnified) {
            compShape = unified;
          }
        }
      } catch (...) {
      }
    }

    builder.Add(compound, compShape);
    components.push_back(compShape);
  }

  if (components.empty()) {
    res.error = "STEP export failed to construct any valid faces";
    return res;
  }

  const TopoDS_Shape rootShape = (components.size() == 1) ? components.front() : TopoDS_Shape(compound);

  Message::DefaultMessenger()->RemovePrinters(STANDARD_TYPE(Message_PrinterOStream));
  Interface_Static::SetCVal("xstep.cascade.unit", "MM");
  STEPControl_Writer writer;
#if OCC_VERSION_HEX >= 0x070800
  DESTEP_Parameters params;
  params.WriteSchema = DESTEP_Parameters::WriteMode_StepSchema_AP214IS;
  params.WriteUnit = UnitsMethods_LengthUnit_Millimeter;
  params.WriteModelType = STEPControl_AsIs;
  if (!productName.empty()) {
    params.WriteProductName = productName.c_str();
  }
  const IFSelect_ReturnStatus xferStatus = writer.Transfer(rootShape, STEPControl_AsIs, params);
#else
  Interface_Static::SetCVal("write.step.schema", "AP214IS");
  Interface_Static::SetCVal("write.step.unit", "MM");
  if (!productName.empty()) {
    Interface_Static::SetCVal("write.step.product.name", productName.c_str());
  }
  const IFSelect_ReturnStatus xferStatus = writer.Transfer(rootShape, STEPControl_AsIs);
#endif
  if (xferStatus != IFSelect_RetDone) {
    res.error = "STEP transfer failed";
    return res;
  }

#if OCC_VERSION_HEX >= 0x070700
  std::ostringstream oss;
  const IFSelect_ReturnStatus writeStatus = writer.WriteStream(oss);
  res.step_bytes = oss.str();
#else
  const fs::path tmpPath =
    fs::temp_directory_path() /
    ("openscad_step_export_" + std::to_string(reinterpret_cast<uintptr_t>(&res)) + ".step");
  const IFSelect_ReturnStatus writeStatus = writer.Write(tmpPath.string().c_str());
  if (writeStatus == IFSelect_RetDone) {
    std::ifstream tmpIfs(tmpPath, std::ios::binary);
    std::ostringstream oss;
    oss << tmpIfs.rdbuf();
    res.step_bytes = oss.str();
  }
  std::error_code rmEc;
  fs::remove(tmpPath, rmEc);
#endif
  if (writeStatus != IFSelect_RetDone || res.step_bytes.empty()) {
    res.error = "STEP serialization failed";
    res.step_bytes.clear();
    return res;
  }
  res.ok = true;
  return res;
}

#else  // !ENABLE_OCCT

OcctStepMeshResult occtReadStepFile(const std::string& filename, double, double, const std::string&)
{
  OcctStepMeshResult res;
  res.error = "STEP import requires OpenCASCADE (ENABLE_OCCT): " + filename;
  return res;
}

OcctStepWriteResult occtWriteStepSolid(const std::vector<std::array<double, 3>>&,
                                       const std::vector<std::array<int, 3>>&, const std::string&)
{
  OcctStepWriteResult res;
  res.error = "STEP export requires OpenCASCADE (ENABLE_OCCT)";
  return res;
}

#endif
