#pragma once

#include <ludus/foundation/containers/array.hpp>
#include <ludus/foundation/math/transform.hpp>

namespace ludus::foundation::parsing
{
struct JsonValue;
}

namespace dolomites
{
/// Indexed world-space triangles for the playable summit or surrounding landscape.
struct IndexedLandscape final
{
    ludus::foundation::Array<ludus::foundation::math::Vector3> PositionsWorld;
    ludus::foundation::Array<ludus::foundation::math::Vector3> NormalsWorld;
    ludus::foundation::Array<ludus::foundation::uint32> Indices;
    ludus::foundation::Array<ludus::foundation::math::Vector2> Texcoords;
};

/// Tightly packed sRGB RGBA8 texels shared by the terrain draw items.
struct LandscapeAlbedo final
{
    ludus::foundation::Array<ludus::foundation::uint8> Pixels;
    ludus::foundation::uint32 Width = 0;
    ludus::foundation::uint32 Height = 0;
};

[[nodiscard]] bool BuildTerrainHeightmap(ludus::foundation::parsing::JsonValue recipe,
                                         const ludus::foundation::math::Affine3& terrainToWorld,
                                         IndexedLandscape& outGeometry) noexcept;
} // namespace dolomites
