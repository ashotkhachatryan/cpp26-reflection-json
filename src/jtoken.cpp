#include <reflect_json/core/detail/json_position.hpp>
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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

namespace {

/// Whether a node is a container.
bool is_container(const JToken& token) noexcept {
    const JTokenType type = token.Type();
    return type == JTokenType::Object || type == JTokenType::Array || type == JTokenType::Property ||
           type == JTokenType::Constructor;
}

/// The index of `token` among its parent's children.
std::size_t index_in(const JContainer& parent, const JToken& token) noexcept {
    std::size_t index = 0;
    for (const JToken& child : parent) {
        if (&child == &token) {
            break;
        }
        ++index;
    }
    return index;
}

/// The sibling `offset` places from `token`, or null.
const JToken* sibling(const JToken& token, std::ptrdiff_t offset) noexcept {
    const JContainer* parent = token.Parent();
    if (parent == nullptr) {
        return nullptr;
    }
    const auto index = static_cast<std::ptrdiff_t>(index_in(*parent, token)) + offset;
    if (index < 0 || index >= static_cast<std::ptrdiff_t>(parent->Count())) {
        return nullptr;
    }
    return &parent->begin()[index];
}

} // namespace

JToken* JToken::Next() noexcept { return const_cast<JToken*>(sibling(*this, 1)); }
const JToken* JToken::Next() const noexcept { return sibling(*this, 1); }
JToken* JToken::Previous() noexcept { return const_cast<JToken*>(sibling(*this, -1)); }
const JToken* JToken::Previous() const noexcept { return sibling(*this, -1); }

std::string JToken::Path() const {
    std::vector<detail::json_position> positions;
    const JToken* previous = nullptr;
    for (const JToken* current = this; current != nullptr; current = current->Parent()) {
        if (current->Type() == JTokenType::Property) {
            detail::json_position position(detail::container_type::object);
            position.property_name = static_cast<const JProperty*>(current)->Name();
            positions.push_back(std::move(position));
        } else if ((current->Type() == JTokenType::Array || current->Type() == JTokenType::Constructor) &&
                   previous != nullptr) {
            detail::json_position position(detail::container_type::array);
            position.position = static_cast<int>(index_in(static_cast<const JContainer&>(*current), *previous));
            positions.push_back(std::move(position));
        }
        previous = current;
    }
    std::reverse(positions.begin(), positions.end());
    return detail::build_path(positions, nullptr);
}

JToken::children_range JToken::Children() noexcept {
    if (!is_container(*this)) {
        return {};
    }
    auto& container = static_cast<JContainer&>(*this);
    return {container.begin(), container.end()};
}

JToken::const_children_range JToken::Children() const noexcept {
    if (!is_container(*this)) {
        return {};
    }
    const auto& container = static_cast<const JContainer&>(*this);
    return {container.begin(), container.end()};
}

std::generator<JToken&> JToken::Descendants() {
    for (JToken& child : Children()) {
        co_yield child;
        for (JToken& below : child.Descendants()) {
            co_yield below;
        }
    }
}

std::generator<const JToken&> JToken::Descendants() const {
    for (const JToken& child : Children()) {
        co_yield child;
        for (const JToken& below : child.Descendants()) {
            co_yield below;
        }
    }
}

std::generator<JToken&> JToken::DescendantsAndSelf() {
    co_yield *this;
    for (JToken& below : Descendants()) {
        co_yield below;
    }
}

std::generator<const JToken&> JToken::DescendantsAndSelf() const {
    co_yield *this;
    for (const JToken& below : Descendants()) {
        co_yield below;
    }
}

std::generator<JToken&> JToken::Ancestors() {
    for (JToken* current = parent_; current != nullptr; current = current->parent_) {
        co_yield *current;
    }
}

std::generator<const JToken&> JToken::Ancestors() const {
    for (const JToken* current = parent_; current != nullptr; current = current->parent_) {
        co_yield *current;
    }
}

std::generator<JToken&> JToken::AncestorsAndSelf() {
    for (JToken* current = this; current != nullptr; current = current->parent_) {
        co_yield *current;
    }
}

std::generator<const JToken&> JToken::AncestorsAndSelf() const {
    for (const JToken* current = this; current != nullptr; current = current->parent_) {
        co_yield *current;
    }
}

std::generator<JToken&> JToken::AfterSelf() {
    for (JToken* current = Next(); current != nullptr; current = current->Next()) {
        co_yield *current;
    }
}

std::generator<const JToken&> JToken::AfterSelf() const {
    for (const JToken* current = Next(); current != nullptr; current = current->Next()) {
        co_yield *current;
    }
}

std::generator<JToken&> JToken::BeforeSelf() {
    if (parent_ == nullptr) {
        co_return;
    }
    for (JToken& sibling : *parent_) {
        if (&sibling == this) {
            co_return;
        }
        co_yield sibling;
    }
}

std::generator<const JToken&> JToken::BeforeSelf() const {
    if (parent_ == nullptr) {
        co_return;
    }
    for (const JToken& sibling : static_cast<const JContainer&>(*parent_)) {
        if (&sibling == this) {
            co_return;
        }
        co_yield sibling;
    }
}

std::string_view class_name_of(const JToken& token) noexcept {
    switch (token.Type()) {
    case JTokenType::Object:
        return "JObject";
    case JTokenType::Array:
        return "JArray";
    case JTokenType::Constructor:
        return "JConstructor";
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

JContainer& JContainer::operator=(JContainer&& other) {
    if (is_inside(other) || other.is_inside(*this)) {
        return *this = std::as_const(other);
    }
    children_ = std::move(other.children_);
    other.children_.clear();
    adopt_all();
    return *this;
}

bool JContainer::is_inside(const JToken& ancestor) const noexcept {
    for (const JToken* token = this; token != nullptr; token = token->parent_) {
        if (token == &ancestor) {
            return true;
        }
    }
    return false;
}

void JContainer::adopt_all() noexcept {
    for (const auto& child : children_) {
        child->parent_ = this;
    }
}

std::unique_ptr<JToken> JContainer::take(std::unique_ptr<JToken> item) const {
    if (item == nullptr) {
        throw std::invalid_argument("Can not add a null token.");
    }
    if (item->parent_ != nullptr || is_inside(*item)) {
        return item->clone();
    }
    return item;
}

void JContainer::validate(const JToken& item, const JToken*) const {
    if (item.Type() == JTokenType::Property) {
        throw std::invalid_argument("Can not add " + std::string(class_name_of(item)) + " to " +
                                    std::string(class_name()) + ".");
    }
}

void JContainer::insert_child(std::size_t index, std::unique_ptr<JToken> item) {
    validate(*item, nullptr);
    item->parent_ = this;
    children_.insert(children_.begin() + static_cast<std::ptrdiff_t>(index), std::move(item));
}

std::unique_ptr<JToken> JContainer::replace_child(std::size_t index, std::unique_ptr<JToken> item) {
    validate(*item, children_[index].get());
    item->parent_ = this;
    children_[index]->parent_ = nullptr;
    return std::exchange(children_[index], std::move(item));
}

std::unique_ptr<JToken> JContainer::remove_child(std::size_t index) {
    auto child = std::move(children_[index]);
    children_.erase(children_.begin() + static_cast<std::ptrdiff_t>(index));
    child->parent_ = nullptr;
    return child;
}

void JContainer::clear_children() { children_.clear(); }

std::size_t JContainer::index_of(const JToken& child) const noexcept { return index_in(*this, child); }

JContainer& JToken::required_parent() const {
    if (parent_ == nullptr) {
        throw std::logic_error("The parent is missing.");
    }
    return *parent_;
}

std::unique_ptr<JToken> JToken::Remove() {
    JContainer& parent = required_parent();
    return parent.remove_child(parent.index_of(*this));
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

JProperty::JProperty(JProperty&& other) : JContainer(std::move(other)), name_(other.name_) {
    other.insert_child(0, std::make_unique<JValue>());
}

JProperty& JProperty::operator=(const JProperty& other) {
    if (this != &other) {
        std::string name = other.name_;
        auto* object = static_cast<JObject*>(Parent());
        if (object != nullptr) {
            object->check_rename(*this, name);
        }
        JContainer::operator=(other);
        if (object != nullptr) {
            object->rename(*this, std::move(name));
        } else {
            name_ = std::move(name);
        }
    }
    return *this;
}

JProperty& JProperty::operator=(JProperty&& other) {
    if (is_inside(other) || other.is_inside(*this)) {
        return *this = std::as_const(other);
    }
    auto* object = static_cast<JObject*>(Parent());
    if (object != nullptr) {
        object->check_rename(*this, other.name_);
        object->rename(*this, other.name_);
    } else {
        name_ = other.name_;
    }
    JContainer::operator=(std::move(other));
    other.insert_child(0, std::make_unique<JValue>());
    return *this;
}

namespace {

[[noreturn]] void fixed_property() { throw JsonException("Cannot add or remove items from JProperty."); }

} // namespace

void JProperty::insert_child(std::size_t index, std::unique_ptr<JToken> item) {
    if (Count() != 0) {
        fixed_property();
    }
    JContainer::insert_child(index, std::move(item));
}

std::unique_ptr<JToken> JProperty::remove_child(std::size_t) { fixed_property(); }

void JProperty::clear_children() { fixed_property(); }

// JArray

void JArray::check_index(std::size_t index, std::size_t limit) const {
    if (index >= limit) {
        throw std::out_of_range("Index " + std::to_string(index) + " is out of range for a JArray of " +
                                std::to_string(Count()) + " items.");
    }
}

std::ptrdiff_t JArray::IndexOf(const JToken& item) const noexcept {
    return Contains(item) ? static_cast<std::ptrdiff_t>(index_of(item)) : -1;
}

bool JArray::Remove(const JToken& item) {
    if (!Contains(item)) {
        return false;
    }
    remove_child(index_of(item));
    return true;
}

// JConstructor

JConstructor::JConstructor(std::string name) : name_(std::move(name)) {
    if (name_.empty()) {
        throw std::invalid_argument("Constructor name cannot be empty.");
    }
}

JConstructor& JConstructor::operator=(const JConstructor& other) {
    // `other` may be below this one, and go away with its children.
    std::string name = other.name_;
    JContainer::operator=(other);
    name_ = std::move(name);
    return *this;
}

JConstructor& JConstructor::operator=(JConstructor&& other) {
    std::string name = other.name_;
    JContainer::operator=(std::move(other));
    name_ = std::move(name);
    return *this;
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

JObject& JObject::operator=(JObject&& other) {
    if (is_inside(other) || other.is_inside(*this)) {
        return *this = std::as_const(other);
    }
    JContainer::operator=(std::move(other));
    index_ = std::move(other.index_);
    other.index_.clear();
    return *this;
}

void JObject::check_rename(const JProperty& property, const std::string& name) const {
    const auto found = index_.find(name);
    if (found != index_.end() && found->second != &property) {
        throw std::invalid_argument("Can not add property " + name +
                                    " to JObject. Property with the same name already exists on object.");
    }
}

void JObject::rename(JProperty& property, std::string name) {
    index_.erase(property.name_);
    property.name_ = std::move(name);
    index_.emplace(property.name_, &property);
}

void JObject::rebuild_index() {
    index_.clear();
    for (const auto& child : children()) {
        auto* property = static_cast<JProperty*>(child.get());
        index_.emplace(property->Name(), property);
    }
}

void JObject::validate(const JToken& item, const JToken* existing) const {
    if (item.Type() != JTokenType::Property) {
        throw std::invalid_argument("Can not add " + std::string(class_name_of(item)) + " to JObject.");
    }
    const std::string& name = static_cast<const JProperty&>(item).Name();
    const auto found = index_.find(name);
    if (found != index_.end() && existing != &item && found->second != existing) {
        throw std::invalid_argument("Can not add property " + name +
                                    " to JObject. Property with the same name already exists on object.");
    }
}

void JObject::insert_child(std::size_t index, std::unique_ptr<JToken> item) {
    JToken* added = item.get();
    JContainer::insert_child(index, std::move(item));
    auto* property = static_cast<JProperty*>(added);
    index_.emplace(property->Name(), property);
}

std::unique_ptr<JToken> JObject::replace_child(std::size_t index, std::unique_ptr<JToken> item) {
    JToken* added = item.get();
    auto replaced = JContainer::replace_child(index, std::move(item));
    index_.erase(static_cast<const JProperty&>(*replaced).Name());
    auto* property = static_cast<JProperty*>(added);
    index_.emplace(property->Name(), property);
    return replaced;
}

std::unique_ptr<JToken> JObject::remove_child(std::size_t index) {
    auto removed = JContainer::remove_child(index);
    index_.erase(static_cast<const JProperty&>(*removed).Name());
    return removed;
}

void JObject::clear_children() {
    index_.clear();
    JContainer::clear_children();
}

bool JObject::Remove(std::string_view name) {
    const JProperty* property = Property(name);
    if (property == nullptr) {
        return false;
    }
    remove_child(index_of(*property));
    return true;
}

JProperty* JObject::Property(std::string_view name) noexcept {
    const auto found = index_.find(name);
    return found == index_.end() ? nullptr : found->second;
}

const JProperty* JObject::Property(std::string_view name) const noexcept {
    const auto found = index_.find(name);
    return found == index_.end() ? nullptr : found->second;
}

JProperty* JObject::Property(std::string_view name, StringComparison comparison) noexcept {
    return const_cast<JProperty*>(std::as_const(*this).Property(name, comparison));
}

const JProperty* JObject::Property(std::string_view name, StringComparison comparison) const noexcept {
    const JProperty* exact = Property(name);
    if (exact != nullptr || comparison == StringComparison::Ordinal) {
        return exact;
    }
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    for (const JProperty& property : Properties()) {
        if (std::ranges::equal(property.Name(), name, {}, lower, lower)) {
            return &property;
        }
    }
    return nullptr;
}

JToken* JObject::GetValue(std::string_view name, StringComparison comparison) noexcept {
    JProperty* property = Property(name, comparison);
    return property == nullptr ? nullptr : &property->Value();
}

const JToken* JObject::GetValue(std::string_view name, StringComparison comparison) const noexcept {
    const JProperty* property = Property(name, comparison);
    return property == nullptr ? nullptr : &property->Value();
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
