#include "TextMeshBuilder.h"

#define generic GenericFromFreeTypeLibrary
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#undef generic

#include <poly2tri.h>

#include <Atom/RHI.Reflect/BufferDescriptor.h>
#include <Atom/RHI.Reflect/BufferViewDescriptor.h>
#include <Atom/RHI.Reflect/ShaderSemantic.h>
#include <Atom/RPI.Reflect/Buffer/BufferAssetCreator.h>
#include <Atom/RPI.Reflect/Buffer/BufferAssetView.h>
#include <Atom/RPI.Reflect/Model/ModelAssetCreator.h>
#include <Atom/RPI.Reflect/Model/ModelLodAssetCreator.h>
#include <Atom/RPI.Reflect/Model/ModelMaterialSlot.h>
#include <AzCore/IO/FileIO.h>
#include <AzCore/IO/Path/Path.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Uuid.h>
#include <AzCore/std/algorithm.h>
#include <AzCore/std/containers/fixed_vector.h>
#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/functional.h>
#include <AzCore/std/numeric.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>
#include <AzCore/std/string/string_view.h>
#include <cfloat>
#include <vector>

namespace TextMesh
{
    namespace
    {
        constexpr AZ::u32 TextMaterialSlotId = 1;
        constexpr float MinContourArea = 0.01f;
        constexpr float MinOutlineEvaluationPixelHeight = 64.0f;

        struct Contour
        {
            AZStd::vector<AZ::Vector2> m_points;
        };

        struct GlyphShape
        {
            AZStd::vector<Contour> m_contours;
            float m_advanceX = 0.0f;
        };

        struct PositionedGlyph
        {
            GlyphShape m_shape;
            float m_offsetX = 0.0f;
            float m_offsetY = 0.0f;
        };

        struct LineLayout
        {
            AZ::u32 m_startGlyph = 0;
            AZ::u32 m_endGlyph = 0;
            float m_width = 0.0f;
        };

        struct GlyphPolygon
        {
            Contour m_outer;
            AZStd::vector<Contour> m_holes;
        };

        struct Triangle2d
        {
            AZ::Vector2 m_a;
            AZ::Vector2 m_b;
            AZ::Vector2 m_c;
        };

        struct ContourInfo
        {
            Contour m_contour;
            float m_area = 0.0f;
            int m_parentIndex = -1;
            int m_depth = 0;
        };

        class OutlineBuilder
        {
        public:
            explicit OutlineBuilder(float tolerance)
                : m_tolerance(AZ::GetMax(tolerance, 0.01f))
            {
            }

            static AZ::Vector2 ToVector2(const FT_Vector* point)
            {
                return AZ::Vector2(point->x / 64.0f, point->y / 64.0f);
            }

            static int MoveToCallback(const FT_Vector* to, void* user)
            {
                auto* builder = static_cast<OutlineBuilder*>(user);
                builder->FlushCurrentContour();
                builder->m_currentPoint = ToVector2(to);
                builder->m_currentContour.m_points.push_back(builder->m_currentPoint);
                return 0;
            }

            static int LineToCallback(const FT_Vector* to, void* user)
            {
                auto* builder = static_cast<OutlineBuilder*>(user);
                builder->AppendPoint(ToVector2(to));
                return 0;
            }

            static int ConicToCallback(const FT_Vector* control, const FT_Vector* to, void* user)
            {
                auto* builder = static_cast<OutlineBuilder*>(user);
                const AZ::Vector2 controlPoint = ToVector2(control);
                const AZ::Vector2 endPoint = ToVector2(to);
                builder->FlattenQuadratic(builder->m_currentPoint, controlPoint, endPoint, 0);
                builder->m_currentPoint = endPoint;
                return 0;
            }

            static int CubicToCallback(const FT_Vector* control1, const FT_Vector* control2, const FT_Vector* to, void* user)
            {
                auto* builder = static_cast<OutlineBuilder*>(user);
                const AZ::Vector2 controlPoint1 = ToVector2(control1);
                const AZ::Vector2 controlPoint2 = ToVector2(control2);
                const AZ::Vector2 endPoint = ToVector2(to);
                builder->FlattenCubic(builder->m_currentPoint, controlPoint1, controlPoint2, endPoint, 0);
                builder->m_currentPoint = endPoint;
                return 0;
            }

            void AppendPoint(const AZ::Vector2& point)
            {
                if (m_currentContour.m_points.empty() || !m_currentContour.m_points.back().IsClose(point, 0.001f))
                {
                    m_currentContour.m_points.push_back(point);
                }
                m_currentPoint = point;
            }

            void FlushCurrentContour()
            {
                if (m_currentContour.m_points.size() >= 2 && m_currentContour.m_points.front().IsClose(m_currentContour.m_points.back(), 0.001f))
                {
                    m_currentContour.m_points.pop_back();
                }

                if (m_currentContour.m_points.size() >= 3)
                {
                    m_contours.push_back(AZStd::move(m_currentContour));
                }

                m_currentContour = {};
            }

            void FlattenQuadratic(const AZ::Vector2& p0, const AZ::Vector2& p1, const AZ::Vector2& p2, int depth)
            {
                const AZ::Vector2 linearMidpoint = (p0 + p2) * 0.5f;
                const AZ::Vector2 bezierMidpoint = (p0 + p1 * 2.0f + p2) * 0.25f;
                if (depth > 8 || linearMidpoint.GetDistance(bezierMidpoint) <= m_tolerance)
                {
                    AppendPoint(p2);
                    return;
                }

                const AZ::Vector2 p01 = (p0 + p1) * 0.5f;
                const AZ::Vector2 p12 = (p1 + p2) * 0.5f;
                const AZ::Vector2 p012 = (p01 + p12) * 0.5f;

                FlattenQuadratic(p0, p01, p012, depth + 1);
                FlattenQuadratic(p012, p12, p2, depth + 1);
            }

            void FlattenCubic(const AZ::Vector2& p0, const AZ::Vector2& p1, const AZ::Vector2& p2, const AZ::Vector2& p3, int depth)
            {
                const AZ::Vector2 linearMidpoint = (p0 + p3) * 0.5f;
                const AZ::Vector2 bezierMidpoint = (p0 + p1 * 3.0f + p2 * 3.0f + p3) * 0.125f;
                if (depth > 8 || linearMidpoint.GetDistance(bezierMidpoint) <= m_tolerance)
                {
                    AppendPoint(p3);
                    return;
                }

                const AZ::Vector2 p01 = (p0 + p1) * 0.5f;
                const AZ::Vector2 p12 = (p1 + p2) * 0.5f;
                const AZ::Vector2 p23 = (p2 + p3) * 0.5f;
                const AZ::Vector2 p012 = (p01 + p12) * 0.5f;
                const AZ::Vector2 p123 = (p12 + p23) * 0.5f;
                const AZ::Vector2 p0123 = (p012 + p123) * 0.5f;

                FlattenCubic(p0, p01, p012, p0123, depth + 1);
                FlattenCubic(p0123, p123, p23, p3, depth + 1);
            }

            float m_tolerance = 0.75f;
            AZ::Vector2 m_currentPoint = AZ::Vector2::CreateZero();
            Contour m_currentContour;
            AZStd::vector<Contour> m_contours;
        };

        class FreeTypeLibraryHandle
        {
        public:
            FreeTypeLibraryHandle()
            {
                m_valid = FT_Init_FreeType(&m_library) == 0;
            }

            ~FreeTypeLibraryHandle()
            {
                if (m_valid)
                {
                    FT_Done_FreeType(m_library);
                }
            }

            bool IsValid() const
            {
                return m_valid;
            }

            FT_Library Get() const
            {
                return m_library;
            }

        private:
            FT_Library m_library = nullptr;
            bool m_valid = false;
        };

        FreeTypeLibraryHandle& GetFreeTypeLibrary()
        {
            static FreeTypeLibraryHandle library;
            return library;
        }

        float ComputeSignedArea(const AZStd::vector<AZ::Vector2>& points);
        void NormalizeContourWinding(Contour& contour, bool wantCounterClockwise);
        void AppendTriangle(
            GeneratedTextMesh& mesh,
            const AZ::Vector3& a,
            const AZ::Vector3& b,
            const AZ::Vector3& c,
            const AZ::Vector3& normal,
            const AZ::Vector4& tangent);

        bool ResolvePath(const AZStd::string& assetPath, AZStd::string& resolvedPath)
        {
            resolvedPath.clear();

            if (assetPath.empty())
            {
                return false;
            }

            AZStd::string normalizedAssetPath = assetPath;
            AZStd::replace(normalizedAssetPath.begin(), normalizedAssetPath.end(), '\\', '/');

            if (AZ::IO::FileIOBase* fileIo = AZ::IO::FileIOBase::GetInstance())
            {
                if (const auto resolved = fileIo->ResolvePath(normalizedAssetPath.c_str()); resolved.has_value())
                {
                    resolvedPath = resolved->Native();
                    return true;
                }

                if (fileIo->Exists(normalizedAssetPath.c_str()))
                {
                    resolvedPath = normalizedAssetPath;
                    return true;
                }
            }

            resolvedPath = normalizedAssetPath;
            return false;
        }

        bool LoadTextFile(const AZStd::string& path, AZStd::string& contents)
        {
            contents.clear();

            AZ::IO::FileIOStream stream(path.c_str(), AZ::IO::OpenMode::ModeRead);
            if (!stream.IsOpen())
            {
                return false;
            }

            const AZ::IO::SizeType fileSize = stream.GetLength();
            contents.resize_no_construct(aznumeric_cast<size_t>(fileSize));
            return stream.Read(fileSize, contents.data());
        }

        bool ResolveFontFacePathFromFontAsset(const AZStd::string& fontAssetPath, AZStd::string& outFacePath)
        {
            outFacePath.clear();

            AZStd::string resolvedFontAssetPath;
            if (!ResolvePath(fontAssetPath, resolvedFontAssetPath))
            {
                return false;
            }

            AZStd::string fontAssetContents;
            if (!LoadTextFile(resolvedFontAssetPath, fontAssetContents))
            {
                return false;
            }

            const size_t fontTagIndex = fontAssetContents.find("<font");
            if (fontTagIndex == AZStd::string::npos)
            {
                return false;
            }

            const size_t pathAttributeIndex = fontAssetContents.find("path=\"", fontTagIndex);
            if (pathAttributeIndex == AZStd::string::npos)
            {
                return false;
            }

            const size_t valueStart = pathAttributeIndex + 6;
            const size_t valueEnd = fontAssetContents.find('"', valueStart);
            if (valueEnd == AZStd::string::npos || valueEnd <= valueStart)
            {
                return false;
            }

            AZStd::string facePath = fontAssetContents.substr(valueStart, valueEnd - valueStart);
            if (facePath.empty())
            {
                return false;
            }

            AZ::IO::FileIOBase* fileIo = AZ::IO::FileIOBase::GetInstance();
            if (!fileIo)
            {
                return false;
            }

            AZ::IO::Path resolvedFontAssetIoPath(resolvedFontAssetPath.c_str());
            AZ::IO::Path faceIoPath(facePath.c_str());
            if (faceIoPath.IsRelative())
            {
                faceIoPath = AZ::IO::Path(resolvedFontAssetIoPath.ParentPath()) / faceIoPath;
            }

            const AZ::IO::Path normalizedFacePath = faceIoPath.LexicallyNormal();
            if (fileIo->Exists(normalizedFacePath.Native().c_str()))
            {
                outFacePath = normalizedFacePath.Native();
                return true;
            }

            AZStd::string resolvedRawFacePath;
            if (ResolvePath(facePath, resolvedRawFacePath) && fileIo->Exists(resolvedRawFacePath.c_str()))
            {
                outFacePath = resolvedRawFacePath;
                return true;
            }

            const AZ::IO::Path fallbackEngineFontPath =
                AZ::IO::Path("@engroot@/Assets/Engine/Fonts") / normalizedFacePath.Filename();
            AZStd::string resolvedFallbackPath;
            if (ResolvePath(fallbackEngineFontPath.Native().c_str(), resolvedFallbackPath) && fileIo->Exists(resolvedFallbackPath.c_str()))
            {
                outFacePath = resolvedFallbackPath;
                return true;
            }

            outFacePath = normalizedFacePath.Native();
            return false;
        }

        float ComputeFilledArea(const GlyphPolygon& polygon)
        {
            float area = AZStd::abs(ComputeSignedArea(polygon.m_outer.m_points));
            for (const Contour& hole : polygon.m_holes)
            {
                area -= AZStd::abs(ComputeSignedArea(hole.m_points));
            }
            return AZ::GetMax(area, 0.0f);
        }

        float ComputeTriangleArea(const Triangle2d& triangle)
        {
            const AZ::Vector2 ab = triangle.m_b - triangle.m_a;
            const AZ::Vector2 ac = triangle.m_c - triangle.m_a;
            return AZStd::abs(ab.GetX() * ac.GetY() - ab.GetY() * ac.GetX()) * 0.5f;
        }

        float ComputeTriangulationArea(const AZStd::vector<Triangle2d>& triangles)
        {
            float area = 0.0f;
            for (const Triangle2d& triangle : triangles)
            {
                area += ComputeTriangleArea(triangle);
            }
            return area;
        }

        void AppendTriangleToMesh(
            GeneratedTextMesh& mesh,
            const Triangle2d& triangle,
            float z,
            const AZ::Vector3& normal,
            bool reverseWinding)
        {
            const AZ::Vector3 a(triangle.m_a.GetX(), triangle.m_a.GetY(), z);
            const AZ::Vector3 b(triangle.m_b.GetX(), triangle.m_b.GetY(), z);
            const AZ::Vector3 c(triangle.m_c.GetX(), triangle.m_c.GetY(), z);

            if (reverseWinding)
            {
                AppendTriangle(mesh, a, c, b, normal, AZ::Vector4(-1.0f, 0.0f, 0.0f, 1.0f));
            }
            else
            {
                AppendTriangle(mesh, a, b, c, normal, AZ::Vector4(1.0f, 0.0f, 0.0f, 1.0f));
            }
        }

        bool IsPointInsideTriangle(const AZ::Vector2& point, const Triangle2d& triangle)
        {
            const AZ::Vector2 v0 = triangle.m_c - triangle.m_a;
            const AZ::Vector2 v1 = triangle.m_b - triangle.m_a;
            const AZ::Vector2 v2 = point - triangle.m_a;

            const float dot00 = v0.Dot(v0);
            const float dot01 = v0.Dot(v1);
            const float dot02 = v0.Dot(v2);
            const float dot11 = v1.Dot(v1);
            const float dot12 = v1.Dot(v2);

            const float denominator = dot00 * dot11 - dot01 * dot01;
            if (AZStd::abs(denominator) <= AZ::Constants::FloatEpsilon)
            {
                return false;
            }

            const float inverse = 1.0f / denominator;
            const float u = (dot11 * dot02 - dot01 * dot12) * inverse;
            const float v = (dot00 * dot12 - dot01 * dot02) * inverse;
            constexpr float epsilon = 0.0001f;
            return u >= epsilon && v >= epsilon && (u + v) <= (1.0f - epsilon);
        }

        bool TriangulateSimplePolygonEarClipping(const Contour& sourceContour, AZStd::vector<Triangle2d>& outTriangles)
        {
            outTriangles.clear();
            if (sourceContour.m_points.size() < 3)
            {
                return false;
            }

            Contour contour = sourceContour;
            NormalizeContourWinding(contour, true);

            AZStd::vector<size_t> remainingIndices;
            remainingIndices.reserve(contour.m_points.size());
            for (size_t index = 0; index < contour.m_points.size(); ++index)
            {
                remainingIndices.push_back(index);
            }

            constexpr float minEarCross = 0.0001f;
            size_t guard = 0;
            while (remainingIndices.size() > 3 && guard < contour.m_points.size() * contour.m_points.size())
            {
                bool earFound = false;
                for (size_t vertexIndex = 0; vertexIndex < remainingIndices.size(); ++vertexIndex)
                {
                    const size_t prevIndex = remainingIndices[(vertexIndex + remainingIndices.size() - 1) % remainingIndices.size()];
                    const size_t currIndex = remainingIndices[vertexIndex];
                    const size_t nextIndex = remainingIndices[(vertexIndex + 1) % remainingIndices.size()];

                    const AZ::Vector2& a = contour.m_points[prevIndex];
                    const AZ::Vector2& b = contour.m_points[currIndex];
                    const AZ::Vector2& c = contour.m_points[nextIndex];

                    const AZ::Vector2 ab = b - a;
                    const AZ::Vector2 bc = c - b;
                    const float cross = ab.GetX() * bc.GetY() - ab.GetY() * bc.GetX();
                    if (cross <= minEarCross)
                    {
                        continue;
                    }

                    const Triangle2d ear{ a, b, c };
                    bool containsAnyOtherPoint = false;
                    for (size_t testIndex = 0; testIndex < remainingIndices.size(); ++testIndex)
                    {
                        const size_t polygonIndex = remainingIndices[testIndex];
                        if (polygonIndex == prevIndex || polygonIndex == currIndex || polygonIndex == nextIndex)
                        {
                            continue;
                        }

                        if (IsPointInsideTriangle(contour.m_points[polygonIndex], ear))
                        {
                            containsAnyOtherPoint = true;
                            break;
                        }
                    }

                    if (containsAnyOtherPoint)
                    {
                        continue;
                    }

                    outTriangles.push_back(ear);
                    remainingIndices.erase(remainingIndices.begin() + vertexIndex);
                    earFound = true;
                    break;
                }

                if (!earFound)
                {
                    outTriangles.clear();
                    return false;
                }

                ++guard;
            }

            if (remainingIndices.size() == 3)
            {
                outTriangles.push_back({
                    contour.m_points[remainingIndices[0]],
                    contour.m_points[remainingIndices[1]],
                    contour.m_points[remainingIndices[2]] });
            }

            return !outTriangles.empty();
        }

        GlyphPolygon CopyPolygonWithWinding(const GlyphPolygon& sourcePolygon, bool outerCounterClockwise)
        {
            GlyphPolygon polygon = sourcePolygon;
            NormalizeContourWinding(polygon.m_outer, outerCounterClockwise);
            for (Contour& hole : polygon.m_holes)
            {
                NormalizeContourWinding(hole, !outerCounterClockwise);
            }
            return polygon;
        }

        bool TriangulatePolygon(const GlyphPolygon& polygon, AZStd::vector<Triangle2d>& outTriangles)
        {
            outTriangles.clear();
            if (polygon.m_outer.m_points.size() < 3)
            {
                return false;
            }

            AZStd::vector<AZStd::unique_ptr<p2t::Point>> pointStorage;
            std::vector<p2t::Point*> outerPoints;
            pointStorage.reserve(
                polygon.m_outer.m_points.size() +
                AZStd::accumulate(
                    polygon.m_holes.begin(),
                    polygon.m_holes.end(),
                    size_t{ 0 },
                    [](size_t value, const Contour& hole)
                    {
                        return value + hole.m_points.size();
                    }));
            outerPoints.reserve(polygon.m_outer.m_points.size());

            for (const AZ::Vector2& point : polygon.m_outer.m_points)
            {
                pointStorage.push_back(AZStd::make_unique<p2t::Point>(point.GetX(), point.GetY()));
                outerPoints.push_back(pointStorage.back().get());
            }

            p2t::CDT triangulation(outerPoints);
            std::vector<std::vector<p2t::Point*>> holePoints;
            holePoints.reserve(polygon.m_holes.size());
            for (const Contour& hole : polygon.m_holes)
            {
                holePoints.emplace_back();
                holePoints.back().reserve(hole.m_points.size());
                for (const AZ::Vector2& point : hole.m_points)
                {
                    pointStorage.push_back(AZStd::make_unique<p2t::Point>(point.GetX(), point.GetY()));
                    holePoints.back().push_back(pointStorage.back().get());
                }
                triangulation.AddHole(holePoints.back());
            }

            triangulation.Triangulate();
            const std::vector<p2t::Triangle*>& triangles = triangulation.GetTriangles();
            outTriangles.reserve(triangles.size());
            for (p2t::Triangle* triangle : triangles)
            {
                outTriangles.push_back({
                    AZ::Vector2(static_cast<float>(triangle->GetPoint(0)->x), static_cast<float>(triangle->GetPoint(0)->y)),
                    AZ::Vector2(static_cast<float>(triangle->GetPoint(1)->x), static_cast<float>(triangle->GetPoint(1)->y)),
                    AZ::Vector2(static_cast<float>(triangle->GetPoint(2)->x), static_cast<float>(triangle->GetPoint(2)->y)) });
            }

            return !outTriangles.empty();
        }

        void SanitizeContour(Contour& contour)
        {
            constexpr float samePointEpsilon = 0.01f;
            constexpr float collinearEpsilon = 0.001f;

            if (contour.m_points.size() < 3)
            {
                return;
            }

            AZStd::vector<AZ::Vector2> deduplicated;
            deduplicated.reserve(contour.m_points.size());
            for (const AZ::Vector2& point : contour.m_points)
            {
                if (deduplicated.empty() || !deduplicated.back().IsClose(point, samePointEpsilon))
                {
                    deduplicated.push_back(point);
                }
            }

            if (deduplicated.size() >= 2 && deduplicated.front().IsClose(deduplicated.back(), samePointEpsilon))
            {
                deduplicated.pop_back();
            }

            bool changed = true;
            while (changed && deduplicated.size() >= 3)
            {
                changed = false;
                for (size_t index = 0; index < deduplicated.size(); ++index)
                {
                    const AZ::Vector2& prev = deduplicated[(index + deduplicated.size() - 1) % deduplicated.size()];
                    const AZ::Vector2& curr = deduplicated[index];
                    const AZ::Vector2& next = deduplicated[(index + 1) % deduplicated.size()];

                    const AZ::Vector2 ab = curr - prev;
                    const AZ::Vector2 bc = next - curr;
                    if (ab.GetLengthSq() <= AZ::Constants::FloatEpsilon || bc.GetLengthSq() <= AZ::Constants::FloatEpsilon)
                    {
                        deduplicated.erase(deduplicated.begin() + index);
                        changed = true;
                        break;
                    }

                    const float cross = ab.GetX() * bc.GetY() - ab.GetY() * bc.GetX();
                    if (AZStd::abs(cross) <= collinearEpsilon)
                    {
                        deduplicated.erase(deduplicated.begin() + index);
                        changed = true;
                        break;
                    }
                }
            }

            contour.m_points = AZStd::move(deduplicated);
        }

        void SanitizeGlyphContours(AZStd::vector<Contour>& contours)
        {
            for (Contour& contour : contours)
            {
                SanitizeContour(contour);
            }

            contours.erase(
                AZStd::remove_if(
                    contours.begin(),
                    contours.end(),
                    [](const Contour& contour)
                    {
                        const float signedArea = ComputeSignedArea(contour.m_points);
                        return contour.m_points.size() < 3 || AZStd::abs(signedArea) < MinContourArea;
                    }),
                contours.end());
        }

        float ComputeSignedArea(const AZStd::vector<AZ::Vector2>& points)
        {
            float area = 0.0f;
            const size_t pointCount = points.size();
            for (size_t index = 0; index < pointCount; ++index)
            {
                const AZ::Vector2& a = points[index];
                const AZ::Vector2& b = points[(index + 1) % pointCount];
                area += a.GetX() * b.GetY() - b.GetX() * a.GetY();
            }
            return area * 0.5f;
        }

        bool PointInPolygon(const AZ::Vector2& point, const AZStd::vector<AZ::Vector2>& polygon)
        {
            bool inside = false;
            const size_t pointCount = polygon.size();
            for (size_t i = 0, j = pointCount - 1; i < pointCount; j = i++)
            {
                const AZ::Vector2& a = polygon[i];
                const AZ::Vector2& b = polygon[j];
                const bool intersect = ((a.GetY() > point.GetY()) != (b.GetY() > point.GetY())) &&
                    (point.GetX() < (b.GetX() - a.GetX()) * (point.GetY() - a.GetY()) / ((b.GetY() - a.GetY()) + AZ::Constants::FloatEpsilon) + a.GetX());
                if (intersect)
                {
                    inside = !inside;
                }
            }
            return inside;
        }

        void NormalizeContourWinding(Contour& contour, bool wantCounterClockwise)
        {
            const float area = ComputeSignedArea(contour.m_points);
            if ((wantCounterClockwise && area < 0.0f) || (!wantCounterClockwise && area > 0.0f))
            {
                AZStd::reverse(contour.m_points.begin(), contour.m_points.end());
            }
        }

        AZStd::vector<GlyphPolygon> BuildGlyphPolygons(const AZStd::vector<Contour>& contours)
        {
            AZStd::vector<ContourInfo> contourInfos;
            contourInfos.reserve(contours.size());

            for (const Contour& contour : contours)
            {
                if (contour.m_points.size() < 3)
                {
                    continue;
                }

                const float signedArea = ComputeSignedArea(contour.m_points);
                if (AZStd::abs(signedArea) < MinContourArea)
                {
                    continue;
                }

                contourInfos.push_back({ contour, signedArea, -1, 0 });
            }

            for (size_t index = 0; index < contourInfos.size(); ++index)
            {
                const AZ::Vector2 probePoint = contourInfos[index].m_contour.m_points.front();
                float smallestContainingArea = FLT_MAX;
                for (size_t candidateIndex = 0; candidateIndex < contourInfos.size(); ++candidateIndex)
                {
                    if (candidateIndex == index)
                    {
                        continue;
                    }

                    const float candidateArea = AZStd::abs(contourInfos[candidateIndex].m_area);
                    const float contourArea = AZStd::abs(contourInfos[index].m_area);
                    if (candidateArea <= contourArea)
                    {
                        continue;
                    }

                    if (PointInPolygon(probePoint, contourInfos[candidateIndex].m_contour.m_points) && candidateArea < smallestContainingArea)
                    {
                        smallestContainingArea = candidateArea;
                        contourInfos[index].m_parentIndex = static_cast<int>(candidateIndex);
                    }
                }

                int depth = 0;
                int parentIndex = contourInfos[index].m_parentIndex;
                while (parentIndex >= 0)
                {
                    ++depth;
                    parentIndex = contourInfos[parentIndex].m_parentIndex;
                }
                contourInfos[index].m_depth = depth;
            }

            AZStd::vector<GlyphPolygon> polygons;
            AZStd::unordered_map<int, size_t> polygonIndexByContour;
            for (size_t index = 0; index < contourInfos.size(); ++index)
            {
                if ((contourInfos[index].m_depth % 2) == 0)
                {
                    GlyphPolygon polygon;
                    polygon.m_outer = contourInfos[index].m_contour;
                    NormalizeContourWinding(polygon.m_outer, true);
                    polygonIndexByContour[static_cast<int>(index)] = polygons.size();
                    polygons.push_back(AZStd::move(polygon));
                }
            }

            for (size_t index = 0; index < contourInfos.size(); ++index)
            {
                if ((contourInfos[index].m_depth % 2) != 1)
                {
                    continue;
                }

                const int parentIndex = contourInfos[index].m_parentIndex;
                auto polygonIter = polygonIndexByContour.find(parentIndex);
                if (polygonIter == polygonIndexByContour.end())
                {
                    continue;
                }

                Contour hole = contourInfos[index].m_contour;
                NormalizeContourWinding(hole, false);
                polygons[polygonIter->second].m_holes.push_back(AZStd::move(hole));
            }

            return polygons;
        }

        void ScaleGlyphShape(GlyphShape& glyphShape, float scale)
        {
            if (AZ::IsClose(scale, 1.0f, AZ::Constants::FloatEpsilon))
            {
                return;
            }

            glyphShape.m_advanceX *= scale;
            for (Contour& contour : glyphShape.m_contours)
            {
                for (AZ::Vector2& point : contour.m_points)
                {
                    point *= scale;
                }
            }
        }

        AZStd::vector<char32_t> DecodeUtf8(AZStd::string_view text)
        {
            AZStd::vector<char32_t> result;
            for (size_t index = 0; index < text.size();)
            {
                const unsigned char lead = static_cast<unsigned char>(text[index]);
                if (lead < 0x80)
                {
                    result.push_back(static_cast<char32_t>(lead));
                    ++index;
                    continue;
                }

                size_t expectedSize = 0;
                char32_t codepoint = 0;

                if ((lead & 0xE0) == 0xC0)
                {
                    expectedSize = 2;
                    codepoint = lead & 0x1F;
                }
                else if ((lead & 0xF0) == 0xE0)
                {
                    expectedSize = 3;
                    codepoint = lead & 0x0F;
                }
                else if ((lead & 0xF8) == 0xF0)
                {
                    expectedSize = 4;
                    codepoint = lead & 0x07;
                }
                else
                {
                    ++index;
                    continue;
                }

                if (index + expectedSize > text.size())
                {
                    break;
                }

                bool valid = true;
                for (size_t offset = 1; offset < expectedSize; ++offset)
                {
                    const unsigned char continuation = static_cast<unsigned char>(text[index + offset]);
                    if ((continuation & 0xC0) != 0x80)
                    {
                        valid = false;
                        break;
                    }
                    codepoint = (codepoint << 6) | (continuation & 0x3F);
                }

                if (valid)
                {
                    result.push_back(codepoint);
                    index += expectedSize;
                }
                else
                {
                    ++index;
                }
            }

            return result;
        }

        bool LoadGlyphShape(FT_Face face, char32_t codepoint, float curveTolerance, GlyphShape& outShape)
        {
            const FT_UInt glyphIndex = FT_Get_Char_Index(face, static_cast<FT_ULong>(codepoint));
            if (FT_Load_Glyph(face, glyphIndex, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) != 0)
            {
                return false;
            }

            outShape = {};
            outShape.m_advanceX = face->glyph->advance.x / 64.0f;

            if (face->glyph->format != FT_GLYPH_FORMAT_OUTLINE || face->glyph->outline.n_contours <= 0)
            {
                return true;
            }

            OutlineBuilder builder(curveTolerance);
            FT_Outline_Funcs funcs{};
            funcs.move_to = &OutlineBuilder::MoveToCallback;
            funcs.line_to = &OutlineBuilder::LineToCallback;
            funcs.conic_to = &OutlineBuilder::ConicToCallback;
            funcs.cubic_to = &OutlineBuilder::CubicToCallback;

            if (FT_Outline_Decompose(&face->glyph->outline, &funcs, &builder) != 0)
            {
                return false;
            }

            builder.FlushCurrentContour();
            outShape.m_contours = AZStd::move(builder.m_contours);

            SanitizeGlyphContours(outShape.m_contours);

            return true;
        }

        void AppendVertex(
            GeneratedTextMesh& mesh,
            const AZ::Vector3& position,
            const AZ::Vector3& normal,
            const AZ::Vector4& tangent)
        {
            mesh.m_positions.push_back(position);
            mesh.m_normals.push_back(normal);
            mesh.m_tangents.push_back(tangent);
            mesh.m_uvs.push_back(AZ::Vector2::CreateZero());
            mesh.m_localAabb.AddPoint(position);
        }

        void AppendTriangle(
            GeneratedTextMesh& mesh,
            const AZ::Vector3& a,
            const AZ::Vector3& b,
            const AZ::Vector3& c,
            const AZ::Vector3& normal,
            const AZ::Vector4& tangent)
        {
            const AZ::u32 baseIndex = static_cast<AZ::u32>(mesh.m_positions.size());
            AppendVertex(mesh, a, normal, tangent);
            AppendVertex(mesh, b, normal, tangent);
            AppendVertex(mesh, c, normal, tangent);
            mesh.m_indices.push_back(baseIndex);
            mesh.m_indices.push_back(baseIndex + 1);
            mesh.m_indices.push_back(baseIndex + 2);
        }

        void AppendQuad(
            GeneratedTextMesh& mesh,
            const AZ::Vector3& a,
            const AZ::Vector3& b,
            const AZ::Vector3& c,
            const AZ::Vector3& d,
            const AZ::Vector3& normal)
        {
            const AZ::Vector3 triangleNormal = (b - a).Cross(c - a);
            if (triangleNormal.Dot(normal) < 0.0f)
            {
                AppendTriangle(mesh, a, c, b, normal, AZ::Vector4(-1.0f, 0.0f, 0.0f, 1.0f));
                AppendTriangle(mesh, a, d, c, normal, AZ::Vector4(-1.0f, 0.0f, 0.0f, 1.0f));
            }
            else
            {
                AppendTriangle(mesh, a, b, c, normal, AZ::Vector4(1.0f, 0.0f, 0.0f, 1.0f));
                AppendTriangle(mesh, a, c, d, normal, AZ::Vector4(1.0f, 0.0f, 0.0f, 1.0f));
            }
        }

        void AppendExtrudedContour(GeneratedTextMesh& mesh, const Contour& contour, float zFront, float zBack)
        {
            const size_t pointCount = contour.m_points.size();
            for (size_t index = 0; index < pointCount; ++index)
            {
                const AZ::Vector2& p0 = contour.m_points[index];
                const AZ::Vector2& p1 = contour.m_points[(index + 1) % pointCount];
                AZ::Vector2 edge = p1 - p0;
                if (edge.GetLengthSq() < AZ::Constants::FloatEpsilon)
                {
                    continue;
                }

                edge.Normalize();
                const AZ::Vector3 normal(edge.GetY(), -edge.GetX(), 0.0f);

                const AZ::Vector3 front0(p0.GetX(), p0.GetY(), zFront);
                const AZ::Vector3 front1(p1.GetX(), p1.GetY(), zFront);
                const AZ::Vector3 back1(p1.GetX(), p1.GetY(), zBack);
                const AZ::Vector3 back0(p0.GetX(), p0.GetY(), zBack);
                AppendQuad(mesh, front0, front1, back1, back0, normal);
            }
        }

        void FinalizeUvsAndTangents(GeneratedTextMesh& mesh)
        {
            if (!mesh.m_localAabb.IsValid())
            {
                return;
            }

            const AZ::Vector3 min = mesh.m_localAabb.GetMin();
            const AZ::Vector3 extent = mesh.m_localAabb.GetExtents();
            const float width = AZ::GetMax(extent.GetX(), 1.0f);
            const float height = AZ::GetMax(extent.GetY(), 1.0f);

            for (size_t index = 0; index < mesh.m_positions.size(); ++index)
            {
                const AZ::Vector3& position = mesh.m_positions[index];
                mesh.m_uvs[index] = AZ::Vector2((position.GetX() - min.GetX()) / width, (position.GetY() - min.GetY()) / height);

                const AZ::Vector3& normal = mesh.m_normals[index];
                AZ::Vector3 tangent = AZ::Vector3::CreateAxisX();
                if (AZStd::abs(normal.Dot(tangent)) > 0.9f)
                {
                    tangent = AZ::Vector3::CreateAxisY();
                }
                tangent = tangent - normal * tangent.Dot(normal);
                if (tangent.GetLengthSq() <= AZ::Constants::FloatEpsilon)
                {
                    tangent = AZ::Vector3::CreateAxisX();
                }
                else
                {
                    tangent.Normalize();
                }
                mesh.m_tangents[index] = AZ::Vector4(tangent.GetX(), tangent.GetY(), tangent.GetZ(), 1.0f);
            }
        }

        bool CreateBufferAsset(
            const void* data,
            size_t byteCount,
            AZ::RHI::Format format,
            const AZ::Data::AssetId& assetId,
            const AZStd::string& name,
            AZ::Data::Asset<AZ::RPI::BufferAsset>& outAsset)
        {
            AZ::RPI::BufferAssetCreator creator;
            creator.Begin(assetId);

            AZ::RHI::BufferDescriptor descriptor;
            descriptor.m_byteCount = byteCount;
            descriptor.m_bindFlags = AZ::RHI::BufferBindFlags::InputAssembly | AZ::RHI::BufferBindFlags::ShaderRead;
            creator.SetBuffer(data, byteCount, descriptor);
            creator.SetBufferViewDescriptor(
                AZ::RHI::BufferViewDescriptor::CreateTyped(
                    0,
                    static_cast<AZ::u32>(byteCount / AZ::RHI::GetFormatSize(format)),
                    format));
            creator.SetUseCommonPool(AZ::RPI::CommonBufferPoolType::StaticInputAssembly);
            creator.SetBufferName(name);
            return creator.End(outAsset);
        }

        AZStd::vector<float> PackVector2Buffer(const AZStd::vector<AZ::Vector2>& values)
        {
            AZStd::vector<float> packed;
            packed.reserve(values.size() * 2);
            for (const AZ::Vector2& value : values)
            {
                packed.push_back(value.GetX());
                packed.push_back(value.GetY());
            }
            return packed;
        }

        AZStd::vector<float> PackVector3Buffer(const AZStd::vector<AZ::Vector3>& values)
        {
            AZStd::vector<float> packed;
            packed.reserve(values.size() * 3);
            for (const AZ::Vector3& value : values)
            {
                packed.push_back(value.GetX());
                packed.push_back(value.GetY());
                packed.push_back(value.GetZ());
            }
            return packed;
        }

        AZStd::vector<float> PackVector4Buffer(const AZStd::vector<AZ::Vector4>& values)
        {
            AZStd::vector<float> packed;
            packed.reserve(values.size() * 4);
            for (const AZ::Vector4& value : values)
            {
                packed.push_back(value.GetX());
                packed.push_back(value.GetY());
                packed.push_back(value.GetZ());
                packed.push_back(value.GetW());
            }
            return packed;
        }
    } // namespace

    bool GeneratedTextMesh::IsValid() const
    {
        return !m_positions.empty() && !m_indices.empty() &&
            m_positions.size() == m_normals.size() &&
            m_positions.size() == m_tangents.size() &&
            m_positions.size() == m_uvs.size();
    }

    bool BuildTextMeshGeometry(const TextMeshConfiguration& configuration, GeneratedTextMesh& outMesh, AZStd::string& outError)
    {
        outMesh = {};
        outMesh.m_localAabb = AZ::Aabb::CreateNull();
        outError.clear();

        if (configuration.m_text.empty())
        {
            outError = "TextMesh text is empty.";
            return false;
        }

        AZStd::string resolvedFontFacePath;
        if (!ResolveFontFacePathFromFontAsset(configuration.m_fontPath, resolvedFontFacePath))
        {
            outError = AZStd::string::format("Failed to resolve source typeface from font asset '%s'.", configuration.m_fontPath.c_str());
            return false;
        }

        auto& freeTypeLibrary = GetFreeTypeLibrary();
        if (!freeTypeLibrary.IsValid())
        {
            outError = "Failed to initialize FreeType.";
            return false;
        }

        FT_Face face = nullptr;
        if (FT_New_Face(freeTypeLibrary.Get(), resolvedFontFacePath.c_str(), 0, &face) != 0)
        {
            outError = AZStd::string::format("Failed to load font face from '%s'.", resolvedFontFacePath.c_str());
            return false;
        }

        const auto freeFace = AZStd::unique_ptr<FT_FaceRec_, AZStd::function<void(FT_FaceRec_*)>>(
            face,
            [](FT_FaceRec_* facePtr)
            {
                if (facePtr)
                {
                    FT_Done_Face(facePtr);
                }
            });

        const float outputPixelHeight = AZStd::max(configuration.m_fontPixelHeight, 1.0f);
        const float outlineEvaluationPixelHeight = AZStd::max(outputPixelHeight, MinOutlineEvaluationPixelHeight);
        const float outlineScale = outputPixelHeight / outlineEvaluationPixelHeight;

        if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(outlineEvaluationPixelHeight)) != 0)
        {
            outError = "Failed to set font pixel size.";
            return false;
        }

        const AZStd::vector<char32_t> glyphs = DecodeUtf8(configuration.m_text);
        if (glyphs.empty())
        {
            outError = "Failed to decode text into UTF-8 codepoints.";
            return false;
        }

        const float lineHeight =
            (face->size->metrics.height / 64.0f) *
            AZStd::max(configuration.m_lineSpacingMultiplier, 0.01f) *
            outlineScale;
        float penX = 0.0f;
        float penY = 0.0f;
        FT_UInt previousGlyphIndex = 0;

        AZStd::vector<PositionedGlyph> positionedGlyphs;
        AZStd::vector<LineLayout> lines;
        lines.emplace_back();
        lines.back().m_startGlyph = 0;

        for (size_t glyphIndex = 0; glyphIndex < glyphs.size(); ++glyphIndex)
        {
            const char32_t codepoint = glyphs[glyphIndex];
            if (codepoint == U'\n')
            {
                lines.back().m_endGlyph = static_cast<AZ::u32>(positionedGlyphs.size());
                lines.back().m_width = penX;
                penX = 0.0f;
                penY -= lineHeight;
                previousGlyphIndex = 0;
                lines.push_back({});
                lines.back().m_startGlyph = static_cast<AZ::u32>(positionedGlyphs.size());
                continue;
            }

            const FT_UInt currentGlyphIndex = FT_Get_Char_Index(face, static_cast<FT_ULong>(codepoint));
            if (FT_HAS_KERNING(face) && previousGlyphIndex != 0 && currentGlyphIndex != 0)
            {
                FT_Vector kerning{};
                FT_Get_Kerning(face, previousGlyphIndex, currentGlyphIndex, FT_KERNING_DEFAULT, &kerning);
                penX += (kerning.x / 64.0f) * outlineScale;
            }

            GlyphShape glyphShape;
            if (!LoadGlyphShape(face, codepoint, configuration.m_curveTolerance, glyphShape))
            {
                outError = AZStd::string::format("Failed to load glyph outline for codepoint %u.", static_cast<AZ::u32>(codepoint));
                return false;
            }

            ScaleGlyphShape(glyphShape, outlineScale);

            positionedGlyphs.push_back({ AZStd::move(glyphShape), penX, penY });
            penX += positionedGlyphs.back().m_shape.m_advanceX + configuration.m_letterSpacing;
            previousGlyphIndex = currentGlyphIndex;
        }

        lines.back().m_endGlyph = static_cast<AZ::u32>(positionedGlyphs.size());
        lines.back().m_width = penX;

        for (const LineLayout& line : lines)
        {
            float alignmentOffset = 0.0f;
            switch (configuration.m_alignment)
            {
            case HorizontalAlignment::Center:
                alignmentOffset = -line.m_width * 0.5f;
                break;
            case HorizontalAlignment::Right:
                alignmentOffset = -line.m_width;
                break;
            case HorizontalAlignment::Left:
            default:
                break;
            }

            for (AZ::u32 glyphIndex = line.m_startGlyph; glyphIndex < line.m_endGlyph; ++glyphIndex)
            {
                positionedGlyphs[glyphIndex].m_offsetX += alignmentOffset;
            }
        }

        const float zFront = AZStd::max(configuration.m_depth, 0.01f) * 0.5f;
        const float zBack = -zFront;
        for (const PositionedGlyph& positionedGlyph : positionedGlyphs)
        {
            if (positionedGlyph.m_shape.m_contours.empty())
            {
                continue;
            }

            AZStd::vector<Contour> translatedContours = positionedGlyph.m_shape.m_contours;
            for (Contour& contour : translatedContours)
            {
                for (AZ::Vector2& point : contour.m_points)
                {
                    point.SetX(point.GetX() + positionedGlyph.m_offsetX);
                    point.SetY(point.GetY() + positionedGlyph.m_offsetY);
                }
            }

            const AZStd::vector<GlyphPolygon> polygons = BuildGlyphPolygons(translatedContours);
            for (const GlyphPolygon& polygon : polygons)
            {
                const GlyphPolygon ccwPolygon = CopyPolygonWithWinding(polygon, true);
                const GlyphPolygon cwPolygon = CopyPolygonWithWinding(polygon, false);

                AZStd::vector<Triangle2d> ccwTriangles;
                AZStd::vector<Triangle2d> cwTriangles;
                AZStd::vector<Triangle2d> earTriangles;
                const bool hasCcwTriangles = TriangulatePolygon(ccwPolygon, ccwTriangles);
                const bool hasCwTriangles = TriangulatePolygon(cwPolygon, cwTriangles);
                const bool hasEarTriangles = polygon.m_holes.empty() && TriangulateSimplePolygonEarClipping(polygon.m_outer, earTriangles);

                const float targetArea = ComputeFilledArea(polygon);
                const float ccwArea = hasCcwTriangles ? ComputeTriangulationArea(ccwTriangles) : 0.0f;
                const float cwArea = hasCwTriangles ? ComputeTriangulationArea(cwTriangles) : 0.0f;
                const float earArea = hasEarTriangles ? ComputeTriangulationArea(earTriangles) : 0.0f;
                const float ccwCoverageError = AZStd::abs(targetArea - ccwArea);
                const float cwCoverageError = AZStd::abs(targetArea - cwArea);
                const float earCoverageError = AZStd::abs(targetArea - earArea);

                const GlyphPolygon* triangulatedPolygon = nullptr;
                const AZStd::vector<Triangle2d>* triangles = nullptr;

                if (hasEarTriangles && (!hasCcwTriangles && !hasCwTriangles || earCoverageError <= AZ::GetMin(ccwCoverageError, cwCoverageError)))
                {
                    triangulatedPolygon = &ccwPolygon;
                    triangles = &earTriangles;
                }
                else if (hasCcwTriangles && (!hasCwTriangles || ccwCoverageError <= cwCoverageError))
                {
                    triangulatedPolygon = &ccwPolygon;
                    triangles = &ccwTriangles;
                }
                else if (hasCwTriangles)
                {
                    triangulatedPolygon = &cwPolygon;
                    triangles = &cwTriangles;
                }
                else
                {
                    continue;
                }

                for (const Triangle2d& triangle : *triangles)
                {
                    AppendTriangleToMesh(outMesh, triangle, zFront, AZ::Vector3::CreateAxisZ(), false);
                    AppendTriangleToMesh(outMesh, triangle, zBack, -AZ::Vector3::CreateAxisZ(), true);
                }

                AppendExtrudedContour(outMesh, triangulatedPolygon->m_outer, zFront, zBack);
                for (const Contour& hole : triangulatedPolygon->m_holes)
                {
                    AppendExtrudedContour(outMesh, hole, zFront, zBack);
                }
            }
        }

        if (!outMesh.IsValid())
        {
            outError = "Generated text mesh is empty.";
            return false;
        }

        if (configuration.m_centerPivot && outMesh.m_localAabb.IsValid())
        {
            const AZ::Vector3 center = outMesh.m_localAabb.GetCenter();
            outMesh.m_localAabb = AZ::Aabb::CreateNull();
            for (AZ::Vector3& position : outMesh.m_positions)
            {
                position -= center;
                outMesh.m_localAabb.AddPoint(position);
            }
        }

        FinalizeUvsAndTangents(outMesh);
        return true;
    }

    bool BuildTextModelAsset(
        const AZ::EntityId& entityId,
        const GeneratedTextMesh& mesh,
        const AZ::Data::Asset<AZ::RPI::MaterialAsset>& materialAsset,
        AZ::Data::Asset<AZ::RPI::ModelAsset>& outModelAsset,
        AZStd::string& outError)
    {
        outError.clear();

        if (!mesh.IsValid())
        {
            outError = "Text mesh geometry is invalid.";
            return false;
        }

        const AZ::Uuid assetUuid = AZ::Uuid::CreateRandom();
        AZ::u32 subId = 1;
        const auto makeAssetId = [&](AZ::u32 localSubId)
        {
            return AZ::Data::AssetId(assetUuid, localSubId);
        };

        const AZStd::vector<float> packedPositions = PackVector3Buffer(mesh.m_positions);
        const AZStd::vector<float> packedNormals = PackVector3Buffer(mesh.m_normals);
        const AZStd::vector<float> packedTangents = PackVector4Buffer(mesh.m_tangents);
        const AZStd::vector<float> packedUvs = PackVector2Buffer(mesh.m_uvs);

        AZ::Data::Asset<AZ::RPI::BufferAsset> indexBuffer;
        AZ::Data::Asset<AZ::RPI::BufferAsset> positionBuffer;
        AZ::Data::Asset<AZ::RPI::BufferAsset> normalBuffer;
        AZ::Data::Asset<AZ::RPI::BufferAsset> tangentBuffer;
        AZ::Data::Asset<AZ::RPI::BufferAsset> uvBuffer;
        if (!CreateBufferAsset(
                mesh.m_indices.data(),
                mesh.m_indices.size() * sizeof(AZ::u32),
                AZ::RHI::Format::R32_UINT,
                makeAssetId(subId++),
                "TextMeshIndices",
                indexBuffer) ||
            !CreateBufferAsset(
                packedPositions.data(),
                packedPositions.size() * sizeof(float),
                AZ::RHI::Format::R32G32B32_FLOAT,
                makeAssetId(subId++),
                "TextMeshPositions",
                positionBuffer) ||
            !CreateBufferAsset(
                packedNormals.data(),
                packedNormals.size() * sizeof(float),
                AZ::RHI::Format::R32G32B32_FLOAT,
                makeAssetId(subId++),
                "TextMeshNormals",
                normalBuffer) ||
            !CreateBufferAsset(
                packedTangents.data(),
                packedTangents.size() * sizeof(float),
                AZ::RHI::Format::R32G32B32A32_FLOAT,
                makeAssetId(subId++),
                "TextMeshTangents",
                tangentBuffer) ||
            !CreateBufferAsset(
                packedUvs.data(),
                packedUvs.size() * sizeof(float),
                AZ::RHI::Format::R32G32_FLOAT,
                makeAssetId(subId++),
                "TextMeshUvs",
                uvBuffer))
        {
            outError = "Failed to create one or more TextMesh buffer assets.";
            return false;
        }

        const AZ::u32 vertexCount = static_cast<AZ::u32>(mesh.m_positions.size());
        const AZ::u32 indexCount = static_cast<AZ::u32>(mesh.m_indices.size());

        AZ::RPI::ModelLodAssetCreator lodCreator;
        AZ::Data::Asset<AZ::RPI::ModelLodAsset> lodAsset;
        lodCreator.Begin(makeAssetId(subId++));
        lodCreator.SetLodIndexBuffer(indexBuffer);
        lodCreator.AddLodStreamBuffer(positionBuffer);
        lodCreator.AddLodStreamBuffer(normalBuffer);
        lodCreator.AddLodStreamBuffer(uvBuffer);
        lodCreator.AddLodStreamBuffer(tangentBuffer);
        lodCreator.BeginMesh();
        lodCreator.SetMeshName(AZ::Name("TextMesh"));
        lodCreator.SetMeshAabb(mesh.m_localAabb);
        lodCreator.SetMeshMaterialSlot(TextMaterialSlotId);
        lodCreator.SetMeshIndexBuffer(
            AZ::RPI::BufferAssetView(
                indexBuffer,
                AZ::RHI::BufferViewDescriptor::CreateTyped(0, indexCount, AZ::RHI::Format::R32_UINT)));
        lodCreator.AddMeshStreamBuffer(
            AZ::RHI::ShaderSemantic("POSITION"),
            AZ::Name(),
            AZ::RPI::BufferAssetView(
                positionBuffer,
                AZ::RHI::BufferViewDescriptor::CreateTyped(0, vertexCount, AZ::RHI::Format::R32G32B32_FLOAT)));
        lodCreator.AddMeshStreamBuffer(
            AZ::RHI::ShaderSemantic("NORMAL"),
            AZ::Name(),
            AZ::RPI::BufferAssetView(
                normalBuffer,
                AZ::RHI::BufferViewDescriptor::CreateTyped(0, vertexCount, AZ::RHI::Format::R32G32B32_FLOAT)));
        lodCreator.AddMeshStreamBuffer(
            AZ::RHI::ShaderSemantic("UV", 0),
            AZ::Name("UV0"),
            AZ::RPI::BufferAssetView(
                uvBuffer,
                AZ::RHI::BufferViewDescriptor::CreateTyped(0, vertexCount, AZ::RHI::Format::R32G32_FLOAT)));
        lodCreator.AddMeshStreamBuffer(
            AZ::RHI::ShaderSemantic("TANGENT"),
            AZ::Name(),
            AZ::RPI::BufferAssetView(
                tangentBuffer,
                AZ::RHI::BufferViewDescriptor::CreateTyped(0, vertexCount, AZ::RHI::Format::R32G32B32A32_FLOAT)));
        lodCreator.EndMesh();
        if (!lodCreator.End(lodAsset))
        {
            outError = "Failed to finalize TextMesh lod asset.";
            return false;
        }

        AZ::RPI::ModelAssetCreator modelCreator;
        modelCreator.Begin(makeAssetId(subId++));
        modelCreator.SetName(AZStd::string::format("TextMesh_%s", entityId.ToString().c_str()));

        AZ::RPI::ModelMaterialSlot materialSlot;
        materialSlot.m_stableId = TextMaterialSlotId;
        materialSlot.m_displayName = AZ::Name("Default Material");
        materialSlot.m_defaultMaterialAsset = materialAsset;
        modelCreator.AddMaterialSlot(materialSlot);
        modelCreator.AddLodAsset(AZStd::move(lodAsset));

        if (!modelCreator.End(outModelAsset))
        {
            outError = "Failed to finalize TextMesh model asset.";
            return false;
        }

        return true;
    }
} // namespace TextMesh
