#pragma once

#include <cstddef>
#include <cstdint>

namespace NexusCharacter {

constexpr std::uint32_t kAppearanceSchemaVersion = 1;
constexpr std::size_t kAssetIdCapacity = 48;
constexpr std::size_t kMaxAccessories = 4;

enum class BodyType : std::uint8_t {
    Male = 0,
    Female = 1
};

enum class AppearanceError : std::uint8_t {
    None = 0,
    UnsupportedSchema,
    InvalidBodyType,
    MissingBodyModel,
    MissingHeadModel,
    InvalidAssetId
};

// Asset IDs are registry keys, never filesystem paths. The asset registry will
// resolve each key to validated DFF/TXD resources after the renderer is ready.
struct CharacterAppearance {
    std::uint32_t schemaVersion{kAppearanceSchemaVersion};
    BodyType bodyType{BodyType::Male};

    char bodyModel[kAssetIdCapacity]{};
    char headModel[kAssetIdCapacity]{};
    char skinTexture[kAssetIdCapacity]{};
    char faceTexture[kAssetIdCapacity]{};
    char hairModel[kAssetIdCapacity]{};
    char hairTexture[kAssetIdCapacity]{};

    char upperBody[kAssetIdCapacity]{};
    char lowerBody[kAssetIdCapacity]{};
    char footwear[kAssetIdCapacity]{};

    char accessories[kMaxAccessories][kAssetIdCapacity]{};
};

// Validates data only; it does not load models or touch RenderWare/GTA state.
// Empty optional slots are allowed. Body and head model IDs are mandatory.
AppearanceError ValidateAppearance(const CharacterAppearance& appearance) noexcept;

bool IsValidAssetId(const char* value, std::size_t capacity) noexcept;

} // namespace NexusCharacter
