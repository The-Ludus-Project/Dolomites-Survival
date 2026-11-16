#pragma once

#include <ludus/foundation/containers/array.hpp>
#include <ludus/foundation/math/transform.hpp>

namespace ludus::foundation::parsing
{
struct JsonValue;
}

namespace dolomites
{
/// One saved heightmap's world-space triangles, shared by presentation and ground collision.
struct TerrainGeometry final
{
    ludus::foundation::Array<ludus::foundation::math::Vector3> PositionsWorld;
    ludus::foundation::Array<ludus::foundation::uint32> Indices;
    bool hasCollider = false;
};

[[nodiscard]] bool BuildTerrainHeightmap(ludus::foundation::parsing::JsonValue recipe,
                                         const ludus::foundation::math::Affine3& terrainToWorld,
                                         bool hasCollider,
                                         TerrainGeometry& outGeometry) noexcept;
} // namespace dolomites
