#pragma once

#include <ludus/foundation/containers/array.hpp>
#include <ludus/foundation/math/transform.hpp>

namespace ludus::foundation::parsing
{
struct JsonValue;
}

namespace dolomites
{
/// Indexed world-space triangles for the playable heightmap or surrounding landscape.
struct IndexedLandscape final
{
    ludus::foundation::Array<ludus::foundation::math::Vector3> PositionsWorld;
    ludus::foundation::Array<ludus::foundation::uint32> Indices;
};

[[nodiscard]] bool BuildTerrainHeightmap(ludus::foundation::parsing::JsonValue recipe,
                                         const ludus::foundation::math::Affine3& terrainToWorld,
                                         IndexedLandscape& outGeometry) noexcept;
} // namespace dolomites
