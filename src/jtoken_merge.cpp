// Merging containers.
#include <reflect_json/dom/jtoken.hpp>

#include <functional>
#include <unordered_set>
#include <utility>

namespace reflect_json {

namespace {

bool is_null(const JToken& token) noexcept {
    return token.Type() == JTokenType::Null || token.Type() == JTokenType::Undefined;
}

JContainer* as_container(JToken& token) noexcept {
    const JTokenType type = token.Type();
    const bool container =
        type == JTokenType::Object || type == JTokenType::Array || type == JTokenType::Constructor;
    return container ? static_cast<JContainer*>(&token) : nullptr;
}

} // namespace

void JContainer::Merge(const JToken& content, const JsonMergeSettings& settings) {
    if (&content.Root() == &Root()) {
        // Merging changes this tree.
        merge(*content.DeepClone(), settings);
    } else {
        merge(content, settings);
    }
}

void JProperty::merge(const JToken& content, const JsonMergeSettings&) {
    if (content.Type() == JTokenType::Property) {
        const JToken& value = static_cast<const JProperty&>(content).Value();
        if (value.Type() != JTokenType::Null) {
            Value(value);
        }
    }
}

void JObject::merge(const JToken& content, const JsonMergeSettings& settings) {
    if (content.Type() != JTokenType::Object) {
        return;
    }
    for (const JProperty& added : static_cast<const JObject&>(content).Properties()) {
        const JToken& value = added.Value();
        JProperty* existing = Property(added.Name(), settings.PropertyNameComparison);
        if (existing == nullptr) {
            Add(added.Name(), value);
            continue;
        }
        JContainer* container = as_container(existing->Value());
        if (container != nullptr && container->Type() == value.Type()) {
            container->Merge(value, settings);
        } else if (!is_null(value) || settings.MergeNullValueHandling == MergeNullValueHandling::Merge) {
            existing->Value(value);
        }
    }
}

void JArray::merge(const JToken& content, const JsonMergeSettings& settings) {
    if (content.Type() == JTokenType::Array) {
        merge_items(content, settings);
    }
}

void JConstructor::merge(const JToken& content, const JsonMergeSettings& settings) {
    if (content.Type() == JTokenType::Constructor) {
        name_ = static_cast<const JConstructor&>(content).name_;
        merge_items(content, settings);
    }
}

void JContainer::merge_items(const JToken& content, const JsonMergeSettings& settings) {
    switch (settings.MergeArrayHandling) {
    case MergeArrayHandling::Union: {
        const auto equal = [](const JToken* a, const JToken* b) { return DeepEquals(*a, *b); };
        const auto hash = [](const JToken* token) { return JTokenEqualityComparer{}(*token); };
        std::unordered_set<const JToken*, decltype(hash), decltype(equal)> items(Count(), hash, equal);
        for (const JToken& item : std::as_const(*this)) {
            items.insert(&item);
        }
        for (const JToken& item : content.Children()) {
            if (items.insert(&item).second) {
                Add(item);
            }
        }
        break;
    }
    case MergeArrayHandling::Merge: {
        std::size_t index = 0;
        for (const JToken& item : content.Children()) {
            if (index >= Count()) {
                Add(item);
            } else if (JContainer* container = as_container((*this)[index])) {
                container->Merge(item, settings);
            } else if (item.Type() != JTokenType::Null) {
                replace_child(index, take(item));
            }
            ++index;
        }
        break;
    }
    case MergeArrayHandling::Replace:
        clear_children();
        [[fallthrough]];
    case MergeArrayHandling::Concat:
        for (const JToken& item : content.Children()) {
            Add(item);
        }
        break;
    }
}

} // namespace reflect_json
