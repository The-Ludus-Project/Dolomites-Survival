#include "room.h"

#include <ludus/content/scene_cook/scene_assets.h>
#include <ludus/foundation/base/core.h>
#include <ludus/foundation/math/scalar.hpp>
#include <ludus/foundation/parsing/json.hpp>
#include <ludus/gameplay/world/celestial_transform.hpp>
#include <ludus/runtime/resources/scene.h>

#include <cstdio>
#include <cstring>
#include <string_view>

namespace dolomites
{
namespace
{
namespace scene_cook = ludus::content::scene_cook;
namespace celestial = ludus::gameplay::world;
namespace renderer = ludus::graphics::renderer;
namespace resources = ludus::resources;
using ludus::foundation::Array;
namespace parsing = ludus::foundation::parsing;
using ludus::foundation::uint64;
using parsing::JsonDocument;
using parsing::JsonValue;
using parsing::JsonWriter;

constexpr usize MAX_PATH_BYTES = 4096;
constexpr usize MAX_DOCUMENT_BYTES = 256 * 1024;
constexpr usize TRIANGLE_CORNERS = 3;
constexpr float64 MAX_COORDINATE_METRES = 10000;
constexpr float32 MIN_SCALE = 0.001F;
constexpr float32 MAX_SCALE = 1000;
constexpr float32 MIN_SUPPORT_NORMAL_Y = 0.5F;
constexpr float32 LEDGE_SIDE_CLEARANCE_METRES = 0.34F;
constexpr float32 LEDGE_REACH_METRES = 0.95F;
constexpr float32 LANDING_DEPTH_FRACTION = 0.34F;
constexpr std::string_view WORLD_SCHEMA = "ludus.world.default.v1";
constexpr usize BASIS_VALUES = 9;

[[nodiscard]] bool LoadDocument(const char* root, std::string_view relative, JsonDocument& outDocument) noexcept
{
    char path[MAX_PATH_BYTES];
    const int written =
        std::snprintf(path, sizeof(path), "%s/%.*s", root, static_cast<int>(relative.size()), relative.data());
    if (written < 0 || static_cast<usize>(written) >= sizeof(path))
    {
        std::fprintf(stderr, "The trail asset path is too long. Move the project closer to your home directory.\n");
        return false;
    }
    std::FILE* fileOrNull = std::fopen(path, "rb");
    if (fileOrNull == nullptr)
    {
        std::fprintf(stderr, "Could not open %s. Restore the trail asset and Run again.\n", path);
        return false;
    }
    char bytes[MAX_DOCUMENT_BYTES + 1];
    const usize size = std::fread(bytes, 1, sizeof(bytes), fileOrNull);
    const bool hasReadError = std::ferror(fileOrNull) != 0;
    std::fclose(fileOrNull);
    parsing::ParseError error;
    const parsing::JsonLimits limits{ .MaxInputBytes = MAX_DOCUMENT_BYTES };
    if (hasReadError == true || size > MAX_DOCUMENT_BYTES ||
        outDocument.Read({bytes, size}, error, limits) != parsing::ParseStatus::Ok)
    {
        std::fprintf(stderr,
                     "Could not read %s. Check its JSON and the %zu-byte file limit.\n",
                     path,
                     MAX_DOCUMENT_BYTES);
        return false;
    }
    return true;
}

[[nodiscard]] bool IsVersionOne(JsonValue root) noexcept
{
    uint64 version = 0;
    return root.Get("version").Integer(version) && version == 1;
}

[[nodiscard]] bool Number(JsonValue value, float32& outNumber) noexcept
{
    float64 result = 0;
    if (value.Number(result) == false || math::IsFinite(result) == false || math::Abs(result) > MAX_COORDINATE_METRES)
    {
        return false;
    }
    outNumber = static_cast<float32>(result);
    return true;
}

[[nodiscard]] bool ReadVector(JsonValue value, math::Vector3& outVector) noexcept
{
    return value.Array() && value.Count() == TRIANGLE_CORNERS && Number(value.At(0), outVector.X) &&
           Number(value.At(1), outVector.Y) && Number(value.At(2), outVector.Z);
}

[[nodiscard]] bool ReadProfile(JsonValue value, PlayableProfileRules& outProfile) noexcept
{
    math::Vector3 color;
    bool canStepWithBag = false;
    if (value.Object() == false || value.Get("can_step_with_bag").Boolean(canStepWithBag) == false ||
        ReadVector(value.Get("bag_color"), color) == false || color.X < 0 || color.X > 1 || color.Y < 0 ||
        color.Y > 1 || color.Z < 0 || color.Z > 1)
    {
        return false;
    }
    outProfile =
    {
        .BagColor = {color.X, color.Y, color.Z, 1},
        .canStepWithBag = canStepWithBag,
    };
    return true;
}

[[nodiscard]] bool ReadRotation(math::Vector3 angles, math::Quaternion& outRotation) noexcept
{
    math::Quaternion pitch;
    math::Quaternion yaw;
    math::Quaternion roll;
    if (math::TryFromAxisAngle({1, 0, 0}, math::DegreesToRadians(angles.X), pitch) != math::MathStatus::Success ||
        math::TryFromAxisAngle({0, 1, 0}, math::DegreesToRadians(angles.Y), yaw) != math::MathStatus::Success ||
        math::TryFromAxisAngle({0, 0, 1}, math::DegreesToRadians(angles.Z), roll) != math::MathStatus::Success ||
        math::TryNormalize(roll * yaw * pitch, outRotation) != math::MathStatus::Success)
    {
        return false;
    }
    return true;
}

[[nodiscard]] bool ReadTerrainTransform(JsonValue transform, math::Affine3& outTerrainToWorld) noexcept
{
    math::TransformTRS terrain;
    math::Vector3 angles;
    if (Number(transform.Get("x"), terrain.Translation.X) == false ||
        Number(transform.Get("y"), terrain.Translation.Y) == false ||
        Number(transform.Get("z"), terrain.Translation.Z) == false || Number(transform.Get("rx"), angles.X) == false ||
        Number(transform.Get("ry"), angles.Y) == false || Number(transform.Get("rz"), angles.Z) == false ||
        Number(transform.Get("sx"), terrain.Scale.X) == false ||
        Number(transform.Get("sy"), terrain.Scale.Y) == false ||
        Number(transform.Get("sz"), terrain.Scale.Z) == false || terrain.Scale.X < MIN_SCALE ||
        terrain.Scale.Y < MIN_SCALE || terrain.Scale.Z < MIN_SCALE || terrain.Scale.X > MAX_SCALE ||
        terrain.Scale.Y > MAX_SCALE || terrain.Scale.Z > MAX_SCALE || ReadRotation(angles, terrain.Rotation) == false)
    {
        return false;
    }
    outTerrainToWorld = math::ToAffine3(terrain);
    return true;
}

struct EarthObserver final
{
    float64 Days = 0;
    float64 Latitude = 0;
    float64 Longitude = 0;
};

[[nodiscard]] bool ReadEarthObserver(JsonValue value, EarthObserver& outObserver) noexcept
{
    return value.Get("celestialTime").Number(outObserver.Days) == true &&
           value.Get("celestialLatitude").Number(outObserver.Latitude) == true &&
           value.Get("celestialLongitude").Number(outObserver.Longitude) == true;
}

struct LinkedLight final
{
    renderer::DirectLight Direct;
    math::Vector3 BoundaryIlluminance{};
    celestial::EarthCelestialLighting Earth;
    bool isAutomatic = false;
};

[[nodiscard]] JsonValue FindEntityComponents(JsonValue entities, std::string_view id) noexcept
{
    for (usize index = 0; index < entities.Count(); ++index)
    {
        const JsonValue entity = entities.At(index);
        std::string_view entityId;
        if (entity.Get("id").String(entityId) == true && entityId == id)
        {
            return entity.Get("components");
        }
    }
    return {};
}

[[nodiscard]] bool
ReadLinkedLight(JsonValue components, JsonValue observer, uint64 sourceId, LinkedLight& outLight) noexcept
{
    constexpr float64 MAX_LIGHT_LUX = 1'000'000;
    constexpr std::string_view DIRECTIONAL = "directional";
    std::string_view kind;
    const JsonValue light = components.Get("light");
    const JsonValue transform = components.Get("transform");
    math::Vector3 angles;
    math::Quaternion rotation;
    bool isEnabled = false;
    float64 intensity = 0;
    LinkedLight resolved;
    math::Vector3& color = resolved.Direct.Color;
    if (light.Get("kind").String(kind) == false || kind != DIRECTIONAL ||
        light.Get("enabled").Boolean(isEnabled) == false || light.Get("intensity").Number(intensity) == false ||
        math::IsFinite(intensity) == false || intensity < 0 || intensity > MAX_LIGHT_LUX ||
        Number(light.Get("r"), color.X) == false || Number(light.Get("g"), color.Y) == false ||
        Number(light.Get("b"), color.Z) == false || color.X < 0 || color.X > 1 || color.Y < 0 || color.Y > 1 ||
        color.Z < 0 || color.Z > 1 || Number(transform.Get("rx"), angles.X) == false ||
        Number(transform.Get("ry"), angles.Y) == false || Number(transform.Get("rz"), angles.Z) == false ||
        ReadRotation(angles, rotation) == false)
    {
        return false;
    }
    resolved.Direct.SourceId = sourceId;
    resolved.Direct.Intensity = isEnabled == true ? static_cast<float32>(intensity) : 0;
    if (light.Get("rasterShadows").Valid() == true &&
        light.Get("rasterShadows").Boolean(resolved.Direct.ShouldCastRasterShadows) == false)
    {
        return false;
    }
    resolved.BoundaryIlluminance = resolved.Direct.Color * resolved.Direct.Intensity;
    std::string_view role;
    static_cast<void>(light.Get("celestialRole").String(role));
    if (role == "Dynamic Celestial")
    {
        std::string_view driver;
        bool usesManualPhotometry = false;
        const JsonValue manualPhotometry = light.Get("celestialManualPhotometry");
        EarthObserver location;
        if (light.Get("celestialDriver").String(driver) == false || (driver != "Earth Sun" && driver != "Earth Moon") ||
            (manualPhotometry.Valid() == true && manualPhotometry.Boolean(usesManualPhotometry) == false) ||
            ReadEarthObserver(observer, location) == false)
        {
            return false;
        }
        const celestial::EarthCelestialBody body =
            driver == "Earth Sun" ? celestial::EarthCelestialBody::Sun : celestial::EarthCelestialBody::Moon;
        if (celestial::TrySampleEarthCelestialLighting(body,
                                                       location.Days,
                                                       location.Latitude,
                                                       location.Longitude,
                                                       resolved.Earth) == false)
        {
            return false;
        }
        rotation = resolved.Earth.Transform.Rotation;
        resolved.isAutomatic = usesManualPhotometry == false;
        if (resolved.isAutomatic == true && isEnabled == true)
        {
            resolved.BoundaryIlluminance = resolved.Earth.BoundaryIlluminance;
            const math::Vector3 ground = resolved.Earth.GroundIlluminance;
            resolved.Direct.Intensity = math::Max(ground.X, math::Max(ground.Y, ground.Z));
            if (resolved.Direct.Intensity > 0)
            {
                color = ground / resolved.Direct.Intensity;
            }
        }
        if (resolved.Earth.Transform.IsAboveHorizon == false)
        {
            resolved.Direct.Intensity = 0;
        }
    }
    resolved.Direct.Direction = math::Rotate(rotation, {0, 0, -1});
    outLight = resolved;
    return true;
}

void ApplyEarthNightSky(JsonValue observer, renderer::CelestialBackgroundDescription& inoutBackground) noexcept
{
    EarthObserver location;
    celestial::EarthNightSkySample sky;
    if (inoutBackground.StarRadiance == 0 || ReadEarthObserver(observer, location) == false ||
        celestial::TrySampleEarthNightSky(location.Days, location.Latitude, location.Longitude, sky) == false)
    {
        return;
    }
    constexpr float32 MILKY_WAY_RADIANCE = 0.045F; // Matches the editor's dark-sky band in linear nits.
    inoutBackground.MilkyWayRadiance = MILKY_WAY_RADIANCE;
    inoutBackground.GalacticNorthWorld = sky.GalacticNorthWorld;
    inoutBackground.GalacticCenterWorld = sky.GalacticCenterWorld;
    static_assert(celestial::EARTH_VISIBLE_PLANET_COUNT <= renderer::ATMOSPHERE_PLANET_CAPACITY);
    for (usize index = 0; index < sky.Planets.GetSize(); ++index)
    {
        inoutBackground.Planets[index] = {sky.Planets[index].DirectionWorld, sky.Planets[index].Illuminance};
    }
}

[[nodiscard]] bool ReadWorldLighting(JsonValue root, JsonValue entities, WorldLighting& outLighting) noexcept
{
    constexpr uint64 SUN_SOURCE_ID = 1;
    constexpr uint64 MOON_SOURCE_ID = 2;
    JsonValue components;
    for (usize index = 0; index < entities.Count(); ++index)
    {
        const JsonValue candidate = entities.At(index).Get("components");
        if (candidate.Get("atmosphere").Valid() == true)
        {
            if (components.Valid() == true)
            {
                return false;
            }
            components = candidate;
        }
    }
    if (components.Valid() == false)
    {
        outLighting = {};
        return true;
    }
    const JsonValue atmosphere = components.Get("atmosphere");
    const JsonValue observer = root.Get("earth_observer");
    std::string_view preset;
    std::string_view sunId;
    std::string_view moonId;
    bool shouldShowStars = true;
    float32 radiusDegrees = 0;
    math::Affine3 atmosphereToWorld;
    LinkedLight sun;
    const JsonValue moonLink = atmosphere.Get("moon");
    const JsonValue stars = atmosphere.Get("stars");
    if (atmosphere.Get("preset").String(preset) == false || preset != "Earth clear sky" ||
        atmosphere.Get("sun").String(sunId) == false || sunId.empty() == true ||
        (moonLink.Valid() == true && moonLink.String(moonId) == false) || moonId == sunId ||
        (stars.Valid() == true && stars.Boolean(shouldShowStars) == false) ||
        Number(atmosphere.Get("solarRadius"), radiusDegrees) == false || radiusDegrees <= 0 ||
        math::DegreesToRadians(radiusDegrees) >= math::kPiF * 0.5F ||
        ReadTerrainTransform(components.Get("transform"), atmosphereToWorld) == false ||
        ReadLinkedLight(FindEntityComponents(entities, sunId), observer, SUN_SOURCE_ID, sun) == false)
    {
        return false;
    }
    WorldLighting lighting;
    lighting.Atmosphere =
    {
        .IsEnabled = true,
        .SurfaceAnchorWorld = atmosphereToWorld.Translation,
        .SurfaceUpWorld = atmosphereToWorld.Columns[1],
        .DirectionToSunWorld = -sun.Direct.Direction,
        .SolarIlluminance = sun.BoundaryIlluminance,
        .SolarAngularRadiusRadians =
            sun.Earth.AngularRadiusRadians > 0 ? sun.Earth.AngularRadiusRadians : math::DegreesToRadians(radiusDegrees),
        .SunSourceId = SUN_SOURCE_ID,
        .ShouldLightScene = true,
    };
    lighting.Lights[lighting.LightCount++] = sun.Direct;
    renderer::CelestialBackgroundDescription& background = lighting.Atmosphere.Celestial;
    background.IsEnabled = true;
    background.StarRadiance = shouldShowStars == true ? 1.0F : 0;
    bool hasEarthDriver = sun.Earth.AngularRadiusRadians > 0;
    if (moonId.empty() == false)
    {
        LinkedLight moon;
        if (ReadLinkedLight(FindEntityComponents(entities, moonId), observer, MOON_SOURCE_ID, moon) == false)
        {
            return false;
        }
        lighting.Lights[lighting.LightCount++] = moon.Direct;
        background.DirectionToMoonWorld = -moon.Direct.Direction;
        background.DirectionToSunAtMoonWorld = moon.Earth.DirectionToSunAtMoonWorld;
        if (math::LengthSquared(moon.BoundaryIlluminance) > 0)
        {
            const float32 radius = moon.Earth.AngularRadiusRadians > 0
                                       ? moon.Earth.AngularRadiusRadians
                                       : renderer::CelestialBackgroundDescription::DEFAULT_LUNAR_RADIUS_RADIANS;
            background.LunarAngularRadiusRadians = radius;
            constexpr float32 FULL_PHASE_TO_PEAK = 1.5F; // Mean cosine over the projected disk is two thirds.
            const float32 sine = math::Sin(radius);
            background.LunarPeakRadiance =
                moon.isAutomatic == true ? moon.Earth.LunarPeakRadiance
                                         : moon.BoundaryIlluminance * (FULL_PHASE_TO_PEAK / (math::kPiF * sine * sine));
        }
        hasEarthDriver = hasEarthDriver == true || moon.Earth.AngularRadiusRadians > 0;
    }
    if (hasEarthDriver == true)
    {
        ApplyEarthNightSky(observer, background);
    }
    outLighting = lighting;
    return true;
}

[[nodiscard]] bool ReadPlacement(JsonValue placement, math::Affine3& outMeshToParent) noexcept
{
    const JsonValue basis = placement.Get("basis");
    math::Affine3 imported;
    math::TransformTRS adjustment;
    math::Vector3 angles;
    if (basis.Array() == false || basis.Count() != BASIS_VALUES ||
        ReadVector(placement.Get("position"), imported.Translation) == false ||
        ReadVector(placement.Get("rotation"), angles) == false ||
        ReadVector(placement.Get("scale"), adjustment.Scale) == false || adjustment.Scale.X < MIN_SCALE ||
        adjustment.Scale.Y < MIN_SCALE || adjustment.Scale.Z < MIN_SCALE || adjustment.Scale.X > MAX_SCALE ||
        adjustment.Scale.Y > MAX_SCALE || adjustment.Scale.Z > MAX_SCALE)
    {
        return false;
    }
    for (usize column = 0; column < TRIANGLE_CORNERS; ++column)
    {
        math::Vector3& axis = imported.Columns[column];
        const usize first = column * TRIANGLE_CORNERS;
        if (Number(basis.At(first), axis.X) == false || Number(basis.At(first + 1), axis.Y) == false ||
            Number(basis.At(first + 2), axis.Z) == false)
        {
            return false;
        }
    }
    if (ReadRotation(angles, adjustment.Rotation) == false)
    {
        return false;
    }
    outMeshToParent = math::Compose(imported, math::ToAffine3(adjustment));
    return true;
}

bool CopyValue(JsonValue source, JsonWriter& inoutWriter) noexcept
{
    if (source.Array() == true)
    {
        inoutWriter.Raw("[");
        for (usize index = 0; index < source.Count(); ++index)
        {
            if (index != 0)
            {
                inoutWriter.Raw(",");
            }
            if (CopyValue(source.At(index), inoutWriter) == false)
            {
                return false;
            }
        }
        inoutWriter.Raw("]");
        return true;
    }
    if (source.Object() == true)
    {
        inoutWriter.Raw("{");
        for (usize index = 0; index < source.MemberCount(); ++index)
        {
            if (index != 0)
            {
                inoutWriter.Raw(",");
            }
            JsonValue value;
            std::string_view key;
            if (source.MemberAt(index, key, value) == false)
            {
                return false;
            }
            inoutWriter.String(key);
            inoutWriter.Raw(":");
            if (CopyValue(value, inoutWriter) == false)
            {
                return false;
            }
        }
        inoutWriter.Raw("}");
        return true;
    }
    std::string_view string;
    uint64 integer = 0;
    float64 number = 0;
    bool isTrue = false;
    if (source.String(string) == true)
    {
        inoutWriter.String(string);
    }
    else if (source.Integer(integer) == true)
    {
        inoutWriter.Integer(integer);
    }
    else if (source.Number(number) == true)
    {
        inoutWriter.Number(number);
    }
    else if (source.Boolean(isTrue) == true)
    {
        inoutWriter.Boolean(isTrue);
    }
    else if (source.Null() == true)
    {
        inoutWriter.Raw("null");
    }
    else
    {
        return false;
    }
    return true;
}

bool WriteMember(const char* key, JsonValue source, JsonWriter& inoutWriter) noexcept
{
    inoutWriter.String(key);
    inoutWriter.Raw(":");
    return CopyValue(source.Get(key), inoutWriter);
}

// Lower the built-in World's scene placements to the SceneCook level representation.
bool WriteLevel(JsonValue world, JsonWriter& inoutWriter) noexcept
{
    const JsonValue scene = world.Get("scene");
    inoutWriter.Raw("{");
    for (const char* key : {"id", "version", "name", "profile", "camera", "imports"})
    {
        if (WriteMember(key, scene, inoutWriter) == false)
        {
            return false;
        }
        inoutWriter.Raw(",");
    }
    inoutWriter.Raw("\"objects\":[");
    bool hasPrevious = false;
    const JsonValue entities = world.Get("entities");
    for (usize index = 0; index < entities.Count(); ++index)
    {
        const JsonValue entity = entities.At(index);
        const JsonValue placement = entity.Get("scene");
        if (placement.Valid() == false)
        {
            continue;
        }
        math::Affine3 meshToParent;
        if (ReadPlacement(placement, meshToParent) == false)
        {
            return false;
        }
        if (hasPrevious == true)
        {
            inoutWriter.Raw(",");
        }
        hasPrevious = true;
        inoutWriter.Raw("{");
        for (const char* key : {"id", "name"})
        {
            if (WriteMember(key, entity, inoutWriter) == false)
            {
                return false;
            }
            inoutWriter.Raw(",");
        }
        for (const char* key : {"parent", "mesh", "material"})
        {
            if (WriteMember(key, placement, inoutWriter) == false)
            {
                return false;
            }
            inoutWriter.Raw(",");
        }
        inoutWriter.Raw("\"transform\":[");
        for (math::Vector3 column : meshToParent.Columns)
        {
            inoutWriter.Number(column.X);
            inoutWriter.Raw(",");
            inoutWriter.Number(column.Y);
            inoutWriter.Raw(",");
            inoutWriter.Number(column.Z);
            inoutWriter.Raw(",");
        }
        const math::Vector3 position = meshToParent.Translation;
        inoutWriter.Number(position.X);
        inoutWriter.Raw(",");
        inoutWriter.Number(position.Y);
        inoutWriter.Raw(",");
        inoutWriter.Number(position.Z);
        inoutWriter.Raw("]}");
    }
    inoutWriter.Raw("]}");
    return hasPrevious;
}

bool IsListed(JsonValue list, std::string_view id) noexcept
{
    for (usize index = 0; index < list.Count(); ++index)
    {
        std::string_view value;
        if (list.At(index).String(value) == true && value == id)
        {
            return true;
        }
    }
    return false;
}

// The flat game shader uses the linear mean of the cooked base color texture.
math::Vector3 ComputeFlatReflectance(const resources::SceneDefinition& definition,
                                     const resources::SceneMaterial& material) noexcept
{
    constexpr uint32 NO_TEXTURE = ~uint32{0};
    if (material.Texture == NO_TEXTURE)
    {
        return material.HasSourceMaterial == true ? material.Reflectance : math::Vector3{};
    }
    const resources::SceneTexture& texture = definition.Textures[material.Texture];
    constexpr usize CHANNELS_PER_TEXEL = 4;
    constexpr float32 MAX_CHANNEL_CODE = 255.0F;
    math::Vector3d sum{};
    for (usize texel = 0; texel < texture.Pixels.GetSize(); texel += CHANNELS_PER_TEXEL)
    {
        const float32 red = static_cast<float32>(texture.Pixels[texel]) / MAX_CHANNEL_CODE;
        const float32 green = static_cast<float32>(texture.Pixels[texel + 1]) / MAX_CHANNEL_CODE;
        const float32 blue = static_cast<float32>(texture.Pixels[texel + 2]) / MAX_CHANNEL_CODE;
        sum = sum + math::Vector3d{math::DecodeSrgb(red), math::DecodeSrgb(green), math::DecodeSrgb(blue)};
    }
    const float64 count = static_cast<float64>(texture.Pixels.GetSize() / CHANNELS_PER_TEXEL);
    const math::Vector3 mean{static_cast<float32>(sum.X / count),
                             static_cast<float32>(sum.Y / count),
                             static_cast<float32>(sum.Z / count)};
    return math::Hadamard(mean, material.Reflectance);
}

[[nodiscard]] math::Vector3 ConvertToFloat(math::Vector3d world) noexcept
{
    return {static_cast<float32>(world.X), static_cast<float32>(world.Y), static_cast<float32>(world.Z)};
}

[[nodiscard]] math::Vector3d ConvertToDouble(math::Vector3 world) noexcept
{
    return {world.X, world.Y, world.Z};
}

[[nodiscard]] bool ReadMarker(JsonValue entities, std::string_view key, math::Vector3d& outPositionWorld) noexcept
{
    for (usize index = 0; index < entities.Count(); ++index)
    {
        const JsonValue entity = entities.At(index);
        std::string_view id;
        if (entity.Get("id").String(id) == false || id != key)
        {
            continue;
        }
        const JsonValue transform = entity.Get("components").Get("transform");
        math::Vector3 position;
        const JsonValue scene = entity.Get("scene");
        if (scene.Valid() == true)
        {
            std::string_view parent;
            if (scene.Get("parent").String(parent) == true && parent.empty() == true &&
                ReadVector(scene.Get("position"), position) == true)
            {
                outPositionWorld = ConvertToDouble(position);
                return true;
            }
            break;
        }
        if (Number(transform.Get("x"), position.X) && Number(transform.Get("y"), position.Y) &&
            Number(transform.Get("z"), position.Z))
        {
            outPositionWorld = ConvertToDouble(position);
            return true;
        }
        break;
    }
    std::fprintf(stderr,
                 "Trail World needs a valid Transform on %.*s. Restore the spawn marker.\n",
                 static_cast<int>(key.size()),
                 key.data());
    return false;
}

[[nodiscard]] bool ReadChapterAnchor(JsonValue entities,
                                     JsonValue chapter,
                                     std::string_view role,
                                     math::Vector3d& outPositionWorld) noexcept
{
    std::string_view id;
    if (chapter.Get(role).String(id) == true && id.empty() == false &&
        ReadMarker(entities, id, outPositionWorld) == true)
    {
        return true;
    }
    std::fprintf(stderr,
                 "Restore the chapter %.*s binding in trail.runtime.json and its root-level World entity.\n",
                 static_cast<int>(role.size()),
                 role.data());
    return false;
}

[[nodiscard]] bool ReadChapterRoute(JsonValue entities,
                                    JsonValue ids,
                                    math::Vector3d (&outPointsWorld)[MAX_CHAPTER_WAYPOINTS],
                                    usize& outCount) noexcept
{
    if (ids.Array() == false || ids.Count() < 2 || ids.Count() > MAX_CHAPTER_WAYPOINTS)
    {
        return false;
    }
    for (usize index = 0; index < ids.Count(); ++index)
    {
        std::string_view id;
        if (ids.At(index).String(id) == false || ReadMarker(entities, id, outPointsWorld[index]) == false)
        {
            return false;
        }
    }
    outCount = ids.Count();
    return true;
}

[[nodiscard]] bool ReadGirlLine(JsonValue dialogue, std::string_view key, char (&outText)[GIRL_TEXT_BYTES]) noexcept
{
    std::string_view line;
    constexpr unsigned char FIRST_PRINTABLE_CHARACTER = 32;
    if (dialogue.Get(key).String(line) == false || line.empty() == true || line.size() > MAX_GIRL_TEXT_CHARACTERS)
    {
        std::fprintf(stderr,
                     "Set chapter.dialogue.%.*s to one nonempty line of at most %zu UTF-8 bytes.\n",
                     static_cast<int>(key.size()),
                     key.data(),
                     MAX_GIRL_TEXT_CHARACTERS);
        return false;
    }
    for (const unsigned char character : line)
    {
        if (character < FIRST_PRINTABLE_CHARACTER)
        {
            std::fprintf(stderr,
                         "Remove line breaks and control characters from chapter.dialogue.%.*s before Run.\n",
                         static_cast<int>(key.size()),
                         key.data());
            return false;
        }
    }
    std::memcpy(outText, line.data(), line.size());
    outText[line.size()] = '\0';
    return true;
}

[[nodiscard]] bool ReadGirlDialogue(JsonValue dialogue, GirlDialogue& outDialogue) noexcept
{
    if (dialogue.Valid() == false)
    {
        return true;
    }
    return dialogue.Object() == true && ReadGirlLine(dialogue, "landmark_line", outDialogue.LandmarkLine) == true &&
           ReadGirlLine(dialogue, "landmark_intent", outDialogue.LandmarkIntent) == true &&
           ReadGirlLine(dialogue, "landmark_accepted", outDialogue.LandmarkAccepted) == true &&
           ReadGirlLine(dialogue, "rest_line", outDialogue.RestLine) == true &&
           ReadGirlLine(dialogue, "rest_intent", outDialogue.RestIntent) == true &&
           ReadGirlLine(dialogue, "rest_here", outDialogue.RestHere) == true &&
           ReadGirlLine(dialogue, "rest_later", outDialogue.RestLater) == true;
}

[[nodiscard]] bool ReadChapter(JsonValue entities, JsonValue chapter, ChapterLayout& outLayout) noexcept
{
    outLayout = {};
    if (chapter.Valid() == false)
    {
        return true; // Legacy single-leg Worlds retain their original ending.
    }
    if (chapter.Object() == false ||
        ReadChapterAnchor(entities, chapter, "girl_start", outLayout.GirlStartWorld) == false ||
        ReadChapterAnchor(entities, chapter, "departure", outLayout.DepartureWorld) == false ||
        ReadChapterAnchor(entities, chapter, "map", outLayout.MapWorld) == false ||
        ReadChapterAnchor(entities, chapter, "landmark", outLayout.LandmarkWorld) == false ||
        ReadGirlDialogue(chapter.Get("dialogue"), outLayout.Dialogue) == false ||
        ReadChapterAnchor(entities, chapter, "alcove", outLayout.AlcoveWorld) == false ||
        ReadChapterAnchor(entities, chapter, "alcove_obstruction", outLayout.ObstructionWorld) == false ||
        ReadChapterAnchor(entities, chapter, "regroup", outLayout.RegroupWorld) == false ||
        ReadChapterAnchor(entities, chapter, "arrival", outLayout.ArrivalWorld) == false ||
        ReadChapterRoute(entities, chapter.Get("marked"), outLayout.MarkedWorld, outLayout.MarkedCount) == false ||
        ReadChapterRoute(entities, chapter.Get("service"), outLayout.ServiceWorld, outLayout.ServiceCount) == false ||
        chapter.Get("girl_parts").Array() == false || chapter.Get("girl_parts").Count() == 0)
    {
        std::fprintf(stderr, "Restore the chapter bindings: use 2 to 8 root-level route markers and girl meshes.\n");
        return false;
    }
    outLayout.isEnabled = true;
    return true;
}

[[nodiscard]] bool CopyLandscapeMesh(const resources::SceneMesh& mesh,
                                     const math::Affine3& meshToWorld,
                                     IndexedLandscape& outLandscape) noexcept
{
    IndexedLandscape landscape;
    if (mesh.Normals.GetSize() != mesh.Positions.GetSize() || mesh.Texcoords.GetSize() != mesh.Positions.GetSize() ||
        landscape.NormalsWorld.TryResize(mesh.Normals.GetSize()) == false ||
        landscape.PositionsWorld.TryResize(mesh.Positions.GetSize()) == false ||
        landscape.Indices.TryAddRange({mesh.Indices.GetData(), mesh.Indices.GetSize()}) == false ||
        landscape.Texcoords.TryAddRange({mesh.Texcoords.GetData(), mesh.Texcoords.GetSize()}) == false)
    {
        return false;
    }
    for (usize vertex = 0; vertex < mesh.Positions.GetSize(); ++vertex)
    {
        if (math::TryTransformNormal(meshToWorld, mesh.Normals[vertex], landscape.NormalsWorld[vertex]) !=
            math::MathStatus::Success)
        {
            return false;
        }
        landscape.PositionsWorld[vertex] = math::TransformPoint(meshToWorld, mesh.Positions[vertex]);
    }
    outLandscape = ludus::foundation::Move(landscape);
    return true;
}

[[nodiscard]] bool MapPlayableAlbedo(const math::Affine3& sceneryToWorld, IndexedLandscape& inoutTerrain) noexcept
{
    constexpr float32 ATLAS_WIDTH_METRES = 18000;
    math::Affine3 worldToScenery;
    if (math::TryInverse(sceneryToWorld, worldToScenery) != math::MathStatus::Success ||
        inoutTerrain.Texcoords.TryResize(inoutTerrain.PositionsWorld.GetSize()) == false)
    {
        return false;
    }
    for (usize vertex = 0; vertex < inoutTerrain.PositionsWorld.GetSize(); ++vertex)
    {
        const math::Vector3 sceneryPosition = math::TransformPoint(worldToScenery, inoutTerrain.PositionsWorld[vertex]);
        inoutTerrain.Texcoords[vertex] = {0.5F + sceneryPosition.X / ATLAS_WIDTH_METRES,
                                          0.5F + sceneryPosition.Z / ATLAS_WIDTH_METRES};
    }
    return true;
}

[[nodiscard]] bool ReadOptionalBinding(JsonValue bindings, const char* key, std::string_view& outId) noexcept
{
    const JsonValue binding = bindings.Get(key);
    return binding.Valid() == false || (binding.String(outId) == true && outId.empty() == false);
}

[[nodiscard]] bool TakeAlbedo(resources::SceneTexture& inoutTexture, LandscapeAlbedo& outAlbedo) noexcept
{
    if (inoutTexture.IsLinear == true || inoutTexture.Pixels.IsEmpty() == true)
    {
        return false;
    }
    outAlbedo = {ludus::foundation::Move(inoutTexture.Pixels), inoutTexture.Width, inoutTexture.Height};
    return true;
}
} // namespace

math::Vector3d TrailLedge::GetFrontWorld() const noexcept
{
    const float32 center = (MinimumMesh.X + MaximumMesh.X) * 0.5F;
    return ConvertToDouble(math::TransformPoint(MeshToWorld, {center, 0, MaximumMesh.Z}));
}

math::Vector3d TrailLedge::GetTopWorld(float32 depthFraction) const noexcept
{
    const float32 center = (MinimumMesh.X + MaximumMesh.X) * 0.5F;
    const float32 depth = MaximumMesh.Z + (MinimumMesh.Z - MaximumMesh.Z) * depthFraction;
    return ConvertToDouble(math::TransformPoint(MeshToWorld, {center, MaximumMesh.Y, depth}));
}

bool TrailLedge::TryGetLanding(math::Vector3d feetWorld, math::Vector3d& outLandingWorld) const noexcept
{
    const math::Vector3 feetMesh = math::TransformPoint(WorldToMesh, ConvertToFloat(feetWorld));
    const float32 sideClearance = LEDGE_SIDE_CLEARANCE_METRES / math::Length(MeshToWorld.Columns[0]);
    const float32 reach = LEDGE_REACH_METRES / math::Length(MeshToWorld.Columns[2]);
    if (feetMesh.X <= MinimumMesh.X + sideClearance || feetMesh.X >= MaximumMesh.X - sideClearance ||
        feetMesh.Z < MaximumMesh.Z || feetMesh.Z > MaximumMesh.Z + reach)
    {
        return false;
    }
    const float32 depth = MaximumMesh.Z + (MinimumMesh.Z - MaximumMesh.Z) * LANDING_DEPTH_FRACTION;
    outLandingWorld = ConvertToDouble(math::TransformPoint(MeshToWorld, {feetMesh.X, MaximumMesh.Y, depth}));
    return true;
}

bool Room::loadTrail(const char* assetRoot) noexcept
{
    JsonDocument world;
    JsonDocument bindings;
    if (LoadDocument(assetRoot, "authoring/trail.world.json", world) == false ||
        LoadDocument(assetRoot, "authoring/trail.runtime.json", bindings) == false)
    {
        return false;
    }
    const JsonValue entities = world.Root().Get("entities");
    std::string_view worldSchema;
    std::string_view ledgeId;
    std::string_view playerId;
    std::string_view companionId;
    std::string_view bagId;
    std::string_view summitId;
    std::string_view surroundingsId;
    std::string_view detailsId;
    std::string_view shutterId;
    std::string_view repairCordId;
    const JsonValue tiles = bindings.Root().Get("terrain_tiles");
    const JsonValue companionParts = bindings.Root().Get("companion_parts");
    const JsonValue bagParts = bindings.Root().Get("bag_parts");
    const JsonValue armParts = bindings.Root().Get("companion_arm_parts");
    const JsonValue chapter = bindings.Root().Get("chapter");
    const JsonValue girlParts = chapter.Get("girl_parts");
    const JsonValue girlArmParts = chapter.Get("girl_arm_parts");
    if (IsVersionOne(world.Root()) == false || IsVersionOne(bindings.Root()) == false || entities.Array() == false ||
        world.Root().Get("schema").String(worldSchema) == false || worldSchema != WORLD_SCHEMA ||
        bindings.Root().Get("ledge").String(ledgeId) == false ||
        bindings.Root().Get("player_start").String(playerId) == false ||
        bindings.Root().Get("companion_start").String(companionId) == false ||
        bindings.Root().Get("bag_start").String(bagId) == false || companionParts.Array() == false ||
        bagParts.Array() == false || (armParts.Valid() == true && armParts.Array() == false) ||
        bindings.Root().Get("shutter").String(shutterId) == false ||
        bindings.Root().Get("repair_cord").String(repairCordId) == false || shutterId.empty() == true ||
        repairCordId.empty() == true || ReadOptionalBinding(bindings.Root(), "surroundings", surroundingsId) == false ||
        ReadOptionalBinding(bindings.Root(), "playable_terrain", summitId) == false ||
        ReadOptionalBinding(bindings.Root(), "landscape_details", detailsId) == false)
    {
        std::fprintf(stderr, "Open the built-in Dolomites World with its matching trail.runtime.json.\n");
        return false;
    }
    if (tiles.Valid() == true && (tiles.Array() == false || tiles.Count() > MAX_TERRAIN_TILES ||
                                  summitId.empty() == true || surroundingsId.empty() == false))
    {
        std::fprintf(stderr, "Restore the terrain_tiles list and its playable_terrain parent.\n");
        return false;
    }
    if (ReadWorldLighting(world.Root(), entities, mLighting) == false)
    {
        std::fprintf(stderr,
                     "Check the trail World lighting in Properties. Use one Earth clear-sky Atmosphere with valid "
                     "directional Sun and Moon links. Dynamic lights need an Earth Sun or Earth Moon driver and a "
                     "valid Earth observer. Save the World and Run again.\n");
        return false;
    }
    if (ReadMarker(entities, playerId, mPlayerStartWorld) == false ||
        ReadMarker(entities, companionId, mCompanionStartWorld) == false ||
        ReadMarker(entities, bagId, mBagStartWorld) == false)
    {
        return false;
    }
    if (ReadChapter(entities, chapter, mChapter) == false)
    {
        return false;
    }

    const JsonValue profiles = bindings.Root().Get("profiles");
    if (profiles.Valid() == true &&
        (profiles.Object() == false || ReadProfile(profiles.Get("widow"), mWidowProfile) == false ||
         ReadProfile(profiles.Get("technician"), mTechnicianProfile) == false))
    {
        std::fprintf(stderr,
                     "Set both trail profiles in authoring/trail.runtime.json. "
                     "Each needs can_step_with_bag and three bag_color channels in [0, 1].\n");
        return false;
    }

    uint8 levelBytes[MAX_DOCUMENT_BYTES];
    JsonWriter writer(levelBytes);
    std::span<const uint8> level;
    if (WriteLevel(world.Root(), writer) == false || writer.Finish(level) != parsing::ParseStatus::Ok)
    {
        std::fprintf(stderr, "Could not prepare the trail World placements. Verify the imported entities and Save.\n");
        return false;
    }
    Array<uint8> bundle;
    scene_cook::AssetError error;
    if (scene_cook::AssembleLevel(assetRoot, level, {}, bundle, error) == false)
    {
        const std::string_view message = error.Message.View();
        std::fprintf(stderr,
                     "Could not load the trail World assets. %.*s\n",
                     static_cast<int>(message.size()),
                     message.data());
        return false;
    }
    resources::SceneDefinition definition;
    if (resources::SceneDefinition::Decode(bundle.GetData(), bundle.GetSize(), definition) != resources::Status::Ok)
    {
        std::fprintf(stderr, "Could not decode the assembled trail. Restore its cooked assets and Run again.\n");
        return false;
    }

    usize objectIndex = 0;
    usize girlMeshCount = 0;
    usize girlArmMeshCount = 0;
    bool hasLedge = false;
    bool hasShutter = false;
    bool hasRepairCord = false;
    math::Affine3 sceneryToWorld;
    uint32 albedoIndex = ~uint32{0};
    uint32 detailAlbedoIndex = ~uint32{0};
    for (usize index = 0; index < entities.Count(); ++index)
    {
        const JsonValue entity = entities.At(index);
        const JsonValue components = entity.Get("components");
        const JsonValue terrain = components.Get("terrain");
        if (terrain.Valid() == true)
        {
            if (summitId.empty() == false)
            {
                std::fprintf(stderr, "Remove the extra Heightmap from the trail World with a cooked summit.\n");
                return false;
            }
            math::Affine3 terrainToWorld;
            if (mTerrain.Indices.GetSize() != 0 ||
                ReadTerrainTransform(components.Get("transform"), terrainToWorld) == false ||
                BuildTerrainHeightmap(terrain, terrainToWorld, mTerrain) == false)
            {
                std::fprintf(stderr,
                             "Dolomites Run supports one v2 Heightmap with a valid Transform. "
                             "Use the imported heightmap with Carve rivers off and no sculpt strokes.\n");
                return false;
            }
            mHasTerrainCollider = components.Get("staticCollider").Object();
        }
        if (entity.Get("scene").Valid() == false)
        {
            continue;
        }
        std::string_view id;
        if (objectIndex >= definition.Objects.GetSize() || entity.Get("id").String(id) == false)
        {
            return false;
        }
        const resources::SceneObject& object = definition.Objects[objectIndex++];
        const resources::SceneMesh& mesh = definition.Meshes[object.Mesh];
        const resources::SceneMaterial& material = definition.Materials[object.Material];
        if (summitId.empty() == false && id == summitId)
        {
            if (mTerrain.Indices.IsEmpty() == false || components.Get("staticCollider").Object() == false ||
                CopyLandscapeMesh(mesh, object.Transform, mTerrain) == false)
            {
                std::fprintf(stderr, "Restore one Lagazuoi ground mesh with Static Collider in the trail World.\n");
                return false;
            }
            if (surroundingsId.empty() == true)
            {
                albedoIndex = material.Texture;
                if (albedoIndex >= definition.Textures.GetSize())
                {
                    std::fprintf(stderr, "Restore the Lagazuoi terrain material and its winter texture.\n");
                    return false;
                }
            }
            mHasTerrainCollider = true;
            continue;
        }
        if (tiles.Valid() == true && IsListed(tiles, id) == true)
        {
            TerrainTile tile;
            if (components.Get("staticCollider").Object() == false ||
                CopyLandscapeMesh(mesh, object.Transform, tile.Geometry) == false)
            {
                std::fprintf(stderr, "Restore the terrain tile mesh and its Static Collider.\n");
                return false;
            }
            const collision::TriangleMeshSource source{tile.Geometry.PositionsWorld.AsView(),
                                                       tile.Geometry.Indices.AsView()};
            if (collision::TriangleMesh::TryCook(source, {}, tile.Support).Result != collision::Status::Success ||
                mTerrainTiles.TryAdd(ludus::foundation::Move(tile)) == false)
            {
                std::fprintf(stderr, "Check the full-resolution tile geometry and available memory.\n");
                return false;
            }
            continue;
        }
        if (id == surroundingsId || id == detailsId)
        {
            const bool isSurroundings = id == surroundingsId;
            IndexedLandscape& landscape = isSurroundings == true ? mSurroundings : mLandscapeDetails;
            if (components.Get("staticCollider").Valid() == true ||
                CopyLandscapeMesh(mesh, object.Transform, landscape) == false)
            {
                std::fprintf(stderr, "Keep the Lagazuoi landscape meshes render-only with no Static Collider.\n");
                return false;
            }
            if (isSurroundings == true)
            {
                sceneryToWorld = object.Transform;
                albedoIndex = material.Texture;
            }
            else
            {
                detailAlbedoIndex = material.Texture;
            }
            continue;
        }
        const math::Vector3 reflectance = ComputeFlatReflectance(definition, material);
        math::Affine3 meshToWorld = object.Transform;
        SurfaceRole role = SurfaceRole::Decoration;
        if (id == ledgeId)
        {
            role = SurfaceRole::Ledge;
            hasLedge = true;
        }
        else if (IsListed(companionParts, id) == true)
        {
            role = SurfaceRole::Companion;
            meshToWorld.Translation = meshToWorld.Translation - ConvertToFloat(mCompanionStartWorld);
        }
        else if (IsListed(armParts, id) == true)
        {
            role = SurfaceRole::CompanionArm;
            meshToWorld.Translation = meshToWorld.Translation - ConvertToFloat(mCompanionStartWorld);
        }
        else if (IsListed(bagParts, id) == true)
        {
            role = SurfaceRole::Bag;
            meshToWorld.Translation = meshToWorld.Translation - ConvertToFloat(mBagStartWorld);
        }
        else if (IsListed(girlArmParts, id) == true)
        {
            ++girlArmMeshCount;
            role = SurfaceRole::GirlArm;
            meshToWorld.Translation = meshToWorld.Translation - ConvertToFloat(mChapter.GirlStartWorld);
        }
        else if (IsListed(girlParts, id) == true)
        {
            ++girlMeshCount;
            role = SurfaceRole::Girl;
            meshToWorld.Translation = meshToWorld.Translation - ConvertToFloat(mChapter.GirlStartWorld);
        }
        else if (id == shutterId)
        {
            role = SurfaceRole::Shutter;
            hasShutter = true;
            // The shutter is a centered box. Rotate its render mesh about the left edge.
            mShutterHingeWorld = math::TransformPoint(meshToWorld, {-0.5F, 0, 0});
            mShutterCenterWorld = {meshToWorld.Translation.X, meshToWorld.Translation.Y, meshToWorld.Translation.Z};
            meshToWorld.Translation = meshToWorld.Translation - mShutterHingeWorld;
        }
        else if (id == repairCordId)
        {
            role = SurfaceRole::RepairCord;
            hasRepairCord = true;
            mRepairCordWorld = {meshToWorld.Translation.X, meshToWorld.Translation.Y, meshToWorld.Translation.Z};
        }
        else if (entity.Get("components").Get("staticCollider").Object() == true)
        {
            role = SurfaceRole::Blocker;
        }
        if (addTrailMesh(mesh, meshToWorld, {reflectance.X, reflectance.Y, reflectance.Z, 1}, role) == false)
        {
            std::fprintf(stderr,
                         "Could not use trail mesh %.*s. Keep the ledge upright with a supported top.\n",
                         static_cast<int>(id.size()),
                         id.data());
            return false;
        }
    }
    if (mChapter.isEnabled == true && (girlMeshCount != girlParts.Count() || girlArmParts.Array() == false ||
                                       girlArmMeshCount == 0 || girlArmMeshCount != girlArmParts.Count()))
    {
        std::fprintf(stderr, "Restore the distinct girl meshes in chapter.girl_parts and girl_arm_parts before Run.\n");
        return false;
    }
    if (hasLedge == false)
    {
        std::fprintf(stderr, "Restore the Assisted ledge referenced by authoring/trail.runtime.json.\n");
    }
    if (tiles.Valid() == true && tiles.Count() != mTerrainTiles.GetSize())
    {
        std::fprintf(stderr, "Restore missing terrain tiles or correct terrain_tiles in trail.runtime.json.\n");
        return false;
    }
    if (summitId.empty() == false && mTerrain.Indices.IsEmpty() == true)
    {
        std::fprintf(stderr, "Restore the playable_terrain mesh referenced by authoring/trail.runtime.json.\n");
        return false;
    }
    if (surroundingsId.empty() == false && mSurroundings.Indices.IsEmpty() == true)
    {
        std::fprintf(stderr, "Restore the surroundings mesh referenced by authoring/trail.runtime.json.\n");
        return false;
    }
    if (detailsId.empty() == false &&
        (mLandscapeDetails.Indices.IsEmpty() == true || detailAlbedoIndex >= definition.Textures.GetSize()))
    {
        std::fprintf(stderr, "Restore the trail-side details and their landscape texture.\n");
        return false;
    }
    if (albedoIndex < definition.Textures.GetSize())
    {
        if ((summitId.empty() == true && MapPlayableAlbedo(sceneryToWorld, mTerrain) == false) ||
            TakeAlbedo(definition.Textures[albedoIndex], mLandscapeAlbedo) == false)
        {
            return false;
        }
    }
    if (detailAlbedoIndex < definition.Textures.GetSize() && detailAlbedoIndex != albedoIndex &&
        TakeAlbedo(definition.Textures[detailAlbedoIndex], mLandscapeDetailAlbedo) == false)
    {
        return false;
    }
    if (hasShutter == false || hasRepairCord == false)
    {
        std::fprintf(stderr,
                     "Restore the storm shutter and the repair cord referenced by authoring/trail.runtime.json.\n");
        return false;
    }
    addShutterDraft();
    return hasLedge == true && objectIndex == definition.Objects.GetSize();
}

void Room::addShutterDraft() noexcept
{
    constexpr math::Vector4 DRAFT_COLOR{0.67F, 0.80F, 0.88F, 1};
    constexpr math::Vector3 DRAFT_STARTS[]{{0.30F, -0.30F, 0.50F}, {0.45F, 0, 0.61F}, {0.37F, 0.23F, 0.46F}};
    constexpr math::Vector3 DRAFT_LENGTH{0.55F, 0.05F, 0.48F};
    constexpr math::Vector3 DRAFT_THICKNESS{0, 0.023F, 0};
    for (math::Vector3 startLocal : DRAFT_STARTS)
    {
        const math::Vector3 startWorld = mShutterHingeWorld + startLocal;
        const math::Vector3 endWorld = startWorld + DRAFT_LENGTH;
        addSurface(
        {
            .CornersWorld = {startWorld, endWorld, endWorld + DRAFT_THICKNESS, startWorld + DRAFT_THICKNESS},
            .CornerCount = CORNERS_PER_QUAD,
            .Color = DRAFT_COLOR,
            .Role = SurfaceRole::Draft,
        });
    }
}

bool Room::addTrailMesh(const resources::SceneMesh& mesh,
                        const math::Affine3& meshToWorld,
                        math::Vector4 color,
                        SurfaceRole role) noexcept
{
    const bool isLedge = role == SurfaceRole::Ledge;
    bool hasLedgeSupport = false;
    for (usize start = 0; start < mesh.Indices.GetSize(); start += TRIANGLE_CORNERS)
    {
        Surface surface{ .CornerCount = TRIANGLE_CORNERS, .Color = color, .Role = role };
        for (usize corner = 0; corner < TRIANGLE_CORNERS; ++corner)
        {
            surface.CornersWorld[corner] =
                math::TransformPoint(meshToWorld, mesh.Positions[mesh.Indices[start + corner]]);
        }
        if (isLedge == true || role == SurfaceRole::Blocker)
        {
            const math::Vector3 firstWorld = surface.CornersWorld[1] - surface.CornersWorld[0];
            const math::Vector3 secondWorld = surface.CornersWorld[2] - surface.CornersWorld[0];
            math::Vector3 normalWorld;
            if (math::TryNormalize(math::Cross(firstWorld, secondWorld), normalWorld) != math::MathStatus::Success)
            {
                return false;
            }
            const bool isSupport = normalWorld.Y > MIN_SUPPORT_NORMAL_Y;
            surface.Role = isSupport == true ? SurfaceRole::Support : SurfaceRole::Blocker;
            hasLedgeSupport = hasLedgeSupport || isSupport == true;
        }
        addSurface(surface);
    }
    if (isLedge == false)
    {
        return true;
    }
    math::Affine3 worldToMesh;
    const math::Vector3 upWorld = meshToWorld.Columns[1];
    constexpr float32 UPRIGHT_TOLERANCE = 0.0001F;
    if (hasLedgeSupport == false || math::Abs(upWorld.X) > UPRIGHT_TOLERANCE ||
        math::Abs(upWorld.Z) > UPRIGHT_TOLERANCE || upWorld.Y <= 0 ||
        math::TryInverse(meshToWorld, worldToMesh) != math::MathStatus::Success)
    {
        return false;
    }
    math::Vector3 minimum = mesh.Positions[0];
    math::Vector3 maximum = minimum;
    for (math::Vector3 pointMesh : mesh.Positions)
    {
        minimum = {math::Min(minimum.X, pointMesh.X),
                   math::Min(minimum.Y, pointMesh.Y),
                   math::Min(minimum.Z, pointMesh.Z)};
        maximum = {math::Max(maximum.X, pointMesh.X),
                   math::Max(maximum.Y, pointMesh.Y),
                   math::Max(maximum.Z, pointMesh.Z)};
    }
    mLedge = {meshToWorld, worldToMesh, minimum, maximum};
    return maximum.Z > minimum.Z;
}
} // namespace dolomites
