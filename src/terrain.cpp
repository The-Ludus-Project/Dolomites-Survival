#include "terrain.h"

#include <ludus/foundation/base/core.h>
#include <ludus/foundation/math/scalar.hpp>
#include <ludus/foundation/parsing/json.hpp>

#include <string_view>

namespace dolomites
{
namespace
{
namespace math = ludus::foundation::math;
using ludus::foundation::float32;
using ludus::foundation::float64;
using ludus::foundation::uint32;
using ludus::foundation::uint64;
using ludus::foundation::usize;
using ludus::foundation::parsing::JsonValue;

constexpr uint64 HEIGHTMAP_VERSION = 2;
constexpr usize MIN_GRID_SAMPLES = 2;
constexpr usize MAX_GRID_SAMPLES = 64;
constexpr uint64 MAX_HEIGHT_CODE = 65535;
constexpr usize INDICES_PER_CELL = 6;
constexpr float64 MAX_EXTENT_METRES = 256;
constexpr float64 MAX_ELEVATION_METRES = 128;

[[nodiscard]] bool IsSampleCountValid(usize count) noexcept
{
    return count >= MIN_GRID_SAMPLES && count <= MAX_GRID_SAMPLES;
}

[[nodiscard]] bool ReadNumber(JsonValue recipe, const char* key, float64& outNumber) noexcept
{
    return recipe.Get(key).Number(outNumber) && math::IsFinite(outNumber);
}
} // namespace

bool BuildTerrainHeightmap(JsonValue recipe,
                           const math::Affine3& terrainToWorld,
                           bool hasCollider,
                           TerrainGeometry& outGeometry) noexcept
{
    uint64 version = 0;
    std::string_view shape;
    bool hasRivers = false;
    const JsonValue rivers = recipe.Get("rivers");
    if (recipe.Get("version").Integer(version) == false || version != HEIGHTMAP_VERSION ||
        recipe.Get("shape").String(shape) == false || shape != "Heightmap" ||
        recipe.Get("flattenStrokes").Valid() == true || recipe.Get("sculptStrokes").Valid() == true ||
        (rivers.Valid() == true && (rivers.Boolean(hasRivers) == false || hasRivers == true)))
    {
        return false;
    }
    float64 width = 0;
    float64 depth = 0;
    float64 minimumElevation = 0;
    float64 maximumElevation = 0;
    if (ReadNumber(recipe, "width", width) == false || width < 1 || width > MAX_EXTENT_METRES ||
        ReadNumber(recipe, "depth", depth) == false || depth < 1 || depth > MAX_EXTENT_METRES ||
        ReadNumber(recipe, "minimumElevation", minimumElevation) == false || minimumElevation < -MAX_ELEVATION_METRES ||
        ReadNumber(recipe, "maximumElevation", maximumElevation) == false || maximumElevation > MAX_ELEVATION_METRES ||
        minimumElevation > maximumElevation)
    {
        return false;
    }

    const JsonValue heightmap = recipe.Get("heightmap");
    const JsonValue rows = heightmap.Get("rows");
    const usize rowCount = rows.Count();
    const usize columnCount = rows.At(0).Count();
    bool shouldFlipX = false;
    bool shouldFlipZ = false;
    if (rows.Array() == false || IsSampleCountValid(rowCount) == false || IsSampleCountValid(columnCount) == false ||
        heightmap.Get("flipX").Boolean(shouldFlipX) == false || heightmap.Get("flipZ").Boolean(shouldFlipZ) == false)
    {
        return false;
    }

    TerrainGeometry geometry;
    const usize cellsX = columnCount - 1;
    const usize cellsZ = rowCount - 1;
    if (geometry.PositionsWorld.TryResize(rowCount * columnCount) == false ||
        geometry.Indices.TryResize(cellsX * cellsZ * INDICES_PER_CELL) == false)
    {
        return false;
    }
    geometry.hasCollider = hasCollider;
    usize nextIndex = 0;
    for (usize z = 0; z < rowCount; ++z)
    {
        const JsonValue row = rows.At(shouldFlipZ == true ? cellsZ - z : z);
        if (row.Array() == false || row.Count() != columnCount)
        {
            return false;
        }
        const float64 v = static_cast<float64>(z) / cellsZ;
        for (usize x = 0; x < columnCount; ++x)
        {
            uint64 heightCode = 0;
            if (row.At(shouldFlipX == true ? cellsX - x : x).Integer(heightCode) == false ||
                heightCode > MAX_HEIGHT_CODE)
            {
                return false;
            }
            const float64 u = static_cast<float64>(x) / cellsX;
            const float64 elevation =
                math::Lerp(minimumElevation, maximumElevation, static_cast<float64>(heightCode) / MAX_HEIGHT_CODE);
            const math::Vector3 positionTerrain{static_cast<float32>((u - 0.5) * width),
                                                static_cast<float32>(elevation),
                                                static_cast<float32>((v - 0.5) * depth)};
            const usize vertex = z * columnCount + x;
            geometry.PositionsWorld[vertex] = math::TransformPoint(terrainToWorld, positionTerrain);
            if (x < cellsX && z < cellsZ)
            {
                // Match the editor's northeast-to-southwest cell split.
                const uint32 northwest = static_cast<uint32>(vertex);
                const uint32 southwest = static_cast<uint32>(vertex + columnCount);
                geometry.Indices[nextIndex++] = northwest;
                geometry.Indices[nextIndex++] = southwest;
                geometry.Indices[nextIndex++] = northwest + 1;
                geometry.Indices[nextIndex++] = northwest + 1;
                geometry.Indices[nextIndex++] = southwest;
                geometry.Indices[nextIndex++] = southwest + 1;
            }
        }
    }
    outGeometry = ludus::foundation::Move(geometry);
    return true;
}
} // namespace dolomites
