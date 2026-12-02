#include <reflect_json/dom/jtoken.hpp>

#include <stdexcept>
#include <string>
#include <utility>

namespace reflect_json {

std::string ToString(JTokenType type) {
    switch (type) {
    case JTokenType::None:
        return "None";
    case JTokenType::Object:
        return "Object";
    case JTokenType::Array:
        return "Array";
    case JTokenType::Constructor:
        return "Constructor";
    case JTokenType::Property:
        return "Property";
    case JTokenType::Comment:
        return "Comment";
    case JTokenType::Integer:
        return "Integer";
    case JTokenType::Float:
        return "Float";
    case JTokenType::String:
        return "String";
    case JTokenType::Boolean:
        return "Boolean";
    case JTokenType::Null:
        return "Null";
    case JTokenType::Undefined:
        return "Undefined";
    case JTokenType::Date:
        return "Date";
    case JTokenType::Raw:
        return "Raw";
    case JTokenType::Bytes:
        return "Bytes";
    case JTokenType::Guid:
        return "Guid";
    case JTokenType::Uri:
        return "Uri";
    case JTokenType::TimeSpan:
        return "TimeSpan";
    }
    return "Unknown";
}

JToken& JToken::Root() noexcept {
    JToken* token = this;
    while (token->parent_ != nullptr) {
        token = token->parent_;
    }
    return *token;
}

const JToken& JToken::Root() const noexcept {
    const JToken* token = this;
    while (token->parent_ != nullptr) {
        token = token->parent_;
    }
    return *token;
}

std::string_view class_name_of(const JToken& token) noexcept {
    switch (token.Type()) {
    case JTokenType::Object:
        return "JObject";
    case JTokenType::Array:
        return "JArray";
    case JTokenType::Property:
        return "JProperty";
    default:
        return "JValue";
    }
}

// JContainer

JContainer::JContainer(const JContainer& other) : JToken(other) {
    children_.reserve(other.children_.size());
    for (const auto& child : other.children_) {
        children_.push_back(child->clone());
    }
    adopt_all();
}

JContainer::JContainer(JContainer&& other) noexcept : JToken(std::move(other)), children_(std::move(other.children_)) {
    other.children_.clear();
    adopt_all();
}

JContainer& JContainer::operator=(const JContainer& other) {
    if (this != &other) {
        storage copies;
        copies.reserve(other.children_.size());
        for (const auto& child : other.children_) {
            copies.push_back(child->clone());
        }
        children_ = std::move(copies);
        adopt_all();
    }
    return *this;
}

JContainer& JContainer::operator=(JContainer&& other) noexcept {
    if (this != &other) {
        children_ = std::move(other.children_);
        other.children_.clear();
        adopt_all();
    }
    return *this;
}

void JContainer::adopt_all() noexcept {
    for (const auto& child : children_) {
        child->parent_ = this;
    }
}

std::unique_ptr<JToken> JContainer::take(std::unique_ptr<JToken> item) {
    if (item == nullptr) {
        throw std::invalid_argument("Can not add a null token.");
    }
    if (item->parent_ != nullptr) {
        return item->clone();
    }
    return item;
}

void JContainer::validate(const JToken& item) const {
    if (item.Type() == JTokenType::Property) {
        throw std::invalid_argument("Can not add " + std::string(class_name_of(item)) + " to " +
                                    std::string(class_name()) + ".");
    }
}

void JContainer::insert_child(std::size_t index, std::unique_ptr<JToken> item) {
    validate(*item);
    item->parent_ = this;
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index), std::move(item));
}

void JContainer::replace_child(std::size_t index, std::unique_ptr<JToken> item) {
    validate(*item);
    item->parent_ = this;
    children_[index]->parent_ = nullptr;
    children_[index] = std::move(item);
}

// JProperty

JProperty::JProperty(std::string name) : JProperty(std::move(name), JValue()) {}

JProperty::JProperty(std::string name, const JToken& value) : name_(std::move(name)) {
    insert_child(0, take(value));
}

JProperty::JProperty(std::string name, JToken&& value) : name_(std::move(name)) {
    insert_child(0, take(std::move(value)));
}

JProperty::JProperty(std::string name, std::unique_ptr<JToken> value) : name_(std::move(name)) {
    insert_child(0, take(std::move(value)));
}

void JProperty::validate(const JToken& item) const {
    if (item.Type() == JTokenType::Property) {
        throw std::invalid_argument("Can not add JProperty to JProperty.");
    }
}

// JArray

JToken& JArray::operator[](std::size_t index) {
    if (index >= Count()) {
        throw std::out_of_range("Index " + std::to_string(index) + " is out of range for a JArray of " +
                                std::to_string(Count()) + " items.");
    }
    return *children()[index];
}

const JToken& JArray::operator[](std::size_t index) const {
    return const_cast<JArray&>(*this)[index];
}

// JObject

JObject::JObject(const JObject& other) : JContainer(other) { rebuild_index(); }

JObject::JObject(JObject&& other) noexcept : JContainer(std::move(other)), index_(std::move(other.index_)) {
    other.index_.clear();
}

JObject& JObject::operator=(const JObject& other) {
    if (this != &other) {
        JContainer::operator=(other);
        rebuild_index();
    }
    return *this;
}

JObject& JObject::operator=(JObject&& other) noexcept {
    if (this != &other) {
        JContainer::operator=(std::move(other));
        index_ = std::move(other.index_);
        other.index_.clear();
    }
    return *this;
}

void JObject::rebuild_index() {
    index_.clear();
    for (const auto& child : children()) {
        auto* property = static_cast<JProperty*>(child.get());
        index_.emplace(property->Name(), property);
    }
}

void JObject::add_property(std::unique_ptr<JToken> item) {
    auto* property = static_cast<JProperty*>(item.get());
    if (index_.contains(property->Name())) {
        throw std::invalid_argument("Can not add property " + property->Name() +
                                    " to JObject. Property with the same name already exists on object.");
    }
    insert_child(Count(), std::move(item));
    index_.emplace(property->Name(), property);
}

JProperty* JObject::Property(std::string_view name) noexcept {
    const auto found = index_.find(name);
    return found == index_.end() ? nullptr : found->second;
}

const JProperty* JObject::Property(std::string_view name) const noexcept {
    const auto found = index_.find(name);
    return found == index_.end() ? nullptr : found->second;
}

JToken* JObject::GetValue(std::string_view name) noexcept {
    JProperty* property = Property(name);
    return property == nullptr ? nullptr : &property->Value();
}

const JToken* JObject::GetValue(std::string_view name) const noexcept {
    const JProperty* property = Property(name);
    return property == nullptr ? nullptr : &property->Value();
}

} // namespace reflect_json
