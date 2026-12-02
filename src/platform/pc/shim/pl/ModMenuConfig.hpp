#pragma once

// PC (LeviLamina) implementation of the pl::modmenu V2 config schema API.
// Schemas are collected on PC so the settings UI can render the same options
// the Android launcher shows; toJson() serializes them for storage/debugging.

#include <string>
#include <string_view>
#include <vector>

namespace pl::modmenu {

enum class ConfigControlTypeV2 {
    Section,
    Toggle,
    SliderFloat,
    SliderInt,
    ToggleGroup,
    Choice,
    Keybind,
    Color,
    Info,
};

enum class ConfigChoiceStyleV2 {
    Chips,
    Checklist,
    Segmented,
};

enum class ConfigConditionOpV2 {
    Truthy,
    Equals,
    NotEquals,
};

struct ConfigOptionV2 {
    std::string value;
    std::string title;
    std::string description;
    std::string key;
};

struct ConfigConditionV2 {
    std::string key;
    ConfigConditionOpV2 op = ConfigConditionOpV2::Truthy;
    std::vector<std::string> values;
};

struct ConfigNodeV2 {
    std::string id;
    std::string key;
    std::string title;
    std::string category;
    ConfigControlTypeV2 type = ConfigControlTypeV2::Toggle;
    std::string section;
    std::string description;
    std::string defaultValue;
    std::string minValue;
    std::string maxValue;
    std::string step;
    std::string unit;
    std::vector<ConfigOptionV2> options;
    ConfigChoiceStyleV2 choiceStyle = ConfigChoiceStyleV2::Chips;
    std::vector<ConfigConditionV2> visibleWhen;
};

class ConfigSchemaBuilder {
public:
    ConfigSchemaBuilder();
    ~ConfigSchemaBuilder();
    ConfigSchemaBuilder(ConfigSchemaBuilder&&) noexcept;
    ConfigSchemaBuilder& operator=(ConfigSchemaBuilder&&) noexcept;
    ConfigSchemaBuilder& defaultCategory(std::string_view id);
    ConfigSchemaBuilder& category(std::string_view id, std::string_view title, std::string_view description = {});
    ConfigSchemaBuilder& node(ConfigNodeV2 nodeValue);
    std::string toJson() const;

private:
    struct Impl;
    Impl* mImpl;
};

void setConfigSchemaJson(std::string_view moduleId, std::string_view json);

} // namespace pl::modmenu
