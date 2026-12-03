// Converters that write dates in other ways.
#pragma once

#include <reflect_json/serialization/serializer.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <typeinfo>
#include <utility>

namespace reflect_json {

namespace detail {

/// A date type, or an optional one.
template <typename T>
struct date_like : is_date<T> {
    using date = T;
    static constexpr bool nullable = false;
};
template <typename T>
struct date_like<std::optional<T>> : is_date<T> {
    using date = T;
    static constexpr bool nullable = true;
};

template <typename T>
[[nodiscard]] std::optional<DateTime> to_date_time(const T& value) {
    if constexpr (date_like<T>::nullable) {
        return value ? std::optional(DateTime(*value)) : std::nullopt;
    } else {
        return DateTime(value);
    }
}

} // namespace detail

/// The base of the date converters: it converts every date type to and
/// from DateTime. As one of the serializer's Converters it converts
/// DateTime, and sys_time and local_time in the durations of chrono from
/// nanoseconds to hours and days, and optionals of those. As an attribute
/// it converts any sys_time and local_time.
class DateTimeConverterBase : public JsonConverter<> {
public:
    [[nodiscard]] bool CanConvert(const std::type_info& objectType) const override {
        return find(objectType) != nullptr;
    }

    template <typename T>
        requires detail::date_like<T>::value
    void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer&) const {
        if (const auto date = detail::to_date_time(value)) {
            write_date(writer, *date);
        } else {
            writer.WriteNull();
        }
    }

    template <typename T>
        requires detail::date_like<T>::value
    T ReadJson(JsonReader& reader, const T*, const JsonSerializer&) const {
        using date_type = typename detail::date_like<T>::date;
        const auto date = read_date(reader, detail::date_like<T>::nullable, detail::type_name<T>);
        if constexpr (detail::date_like<T>::nullable) {
            if (!date) {
                return std::nullopt;
            }
        }
        date_type result{};
        try {
            detail::from_date_time(date.value(), result);
        } catch (const std::out_of_range&) {
            detail::throw_conversion_error<date_type>(reader);
        }
        return result;
    }

    void write_untyped(JsonWriter& writer, const void* value, const std::type_info& objectType,
                       const JsonSerializer& serializer) const final {
        access_for(objectType).write(*this, writer, value, serializer);
    }

    void read_untyped(JsonReader& reader, void* value, bool, const std::type_info& objectType,
                      const JsonSerializer& serializer) const final {
        access_for(objectType).read(*this, reader, value, serializer);
    }

protected:
    virtual void write_date(JsonWriter& writer, const DateTime& date) const = 0;

    /// Reads the date at the reader. No value is null, and only given when
    /// `nullable`; `type` is the name of the type being read.
    [[nodiscard]] virtual std::optional<DateTime> read_date(JsonReader& reader, bool nullable,
                                                            std::string_view type) const = 0;

    /// Whether the token is null; throws if that isn't allowed.
    static bool is_null(JsonReader& reader, bool nullable, std::string_view type) {
        if (reader.TokenType() != JsonToken::Null) {
            return false;
        }
        if (!nullable) {
            detail::throw_serialization_error(reader, "Cannot convert null value to " + std::string(type) + ".");
        }
        return true;
    }

private:
    struct access {
        const std::type_info* type;
        void (*write)(const DateTimeConverterBase&, JsonWriter&, const void*, const JsonSerializer&);
        void (*read)(const DateTimeConverterBase&, JsonReader&, void*, const JsonSerializer&);
    };

    template <typename T>
    static access access_of() {
        return {&typeid(T),
                [](const DateTimeConverterBase& converter, JsonWriter& writer, const void* value,
                   const JsonSerializer& serializer) {
                    converter.WriteJson(writer, *static_cast<const T*>(value), serializer);
                },
                [](const DateTimeConverterBase& converter, JsonReader& reader, void* value,
                   const JsonSerializer& serializer) {
                    *static_cast<T*>(value) = converter.ReadJson<T>(reader, nullptr, serializer);
                }};
    }

    template <typename... Dates>
    static auto table_of(std::tuple<Dates...>*) {
        return std::array{access_of<Dates>()..., access_of<std::optional<Dates>>()...};
    }

    static const access* find(const std::type_info& type) {
        using namespace std::chrono;
        using dates = std::tuple<DateTime, sys_time<nanoseconds>, sys_time<microseconds>, sys_time<milliseconds>,
                                 sys_time<seconds>, sys_time<minutes>, sys_time<hours>, sys_time<days>,
                                 local_time<nanoseconds>, local_time<microseconds>, local_time<milliseconds>,
                                 local_time<seconds>, local_time<minutes>, local_time<hours>, local_time<days>>;
        static const auto table = table_of(static_cast<dates*>(nullptr));
        for (const access& entry : table) {
            if (*entry.type == type) {
                return &entry;
            }
        }
        return nullptr;
    }

    static const access& access_for(const std::type_info& type) {
        const access* found = find(type);
        if (found == nullptr) {
            throw JsonSerializationException::Create(
                std::string("This date converter can't convert type ") + type.name() + ".", "", std::nullopt);
        }
        return *found;
    }
};

/// Writes dates by a pattern (see DateTime::ToString), or as ISO 8601.
class IsoDateTimeConverter : public DateTimeConverterBase {
public:
    /// ISO 8601.
    IsoDateTimeConverter() = default;

    explicit IsoDateTimeConverter(std::string_view dateTimeFormat,
                                  reflect_json::DateTimeZoneHandling zoneHandling =
                                      reflect_json::DateTimeZoneHandling::RoundtripKind)
        : format_(dateTimeFormat), zone_(zoneHandling) {}

    /// The pattern, or empty for ISO 8601. Text is only read by the pattern
    /// if there is one.
    [[nodiscard]] const std::string& DateTimeFormat() const noexcept { return format_; }
    void DateTimeFormat(std::string value) noexcept { format_ = std::move(value); }

    /// What dates are converted to before they are written and after they
    /// are read. The default is RoundtripKind: they stay as they are.
    [[nodiscard]] reflect_json::DateTimeZoneHandling DateTimeZoneHandling() const noexcept { return zone_; }
    void DateTimeZoneHandling(reflect_json::DateTimeZoneHandling value) noexcept { zone_ = value; }

protected:
    void write_date(JsonWriter& writer, const DateTime& date) const override {
        writer.WriteValue(std::string_view(date.WithZone(zone_).ToString(std::string_view(format_))));
    }

    std::optional<DateTime> read_date(JsonReader& reader, bool nullable, std::string_view type) const override {
        if (is_null(reader, nullable, type)) {
            return std::nullopt;
        }
        std::optional<DateTime> date;
        if (const auto* held = std::get_if<DateTime>(&reader.Value())) {
            date = *held;
        } else if (reader.TokenType() != JsonToken::String) {
            detail::throw_serialization_error(
                reader, "Unexpected token parsing date. Expected String, got " + ToString(reader.TokenType()) + ".");
        } else {
            const auto& text = std::get<std::string>(reader.Value());
            if (text.empty() && nullable) {
                return std::nullopt;
            }
            date = DateTime::TryParseExact(text, format_);
        }
        if (!date) {
            detail::throw_conversion_error(reader, type);
        }
        return date->WithZone(zone_);
    }

private:
    std::string format_;
    reflect_json::DateTimeZoneHandling zone_ = reflect_json::DateTimeZoneHandling::RoundtripKind;
};

/// Writes dates as the whole seconds since 1970 in UTC.
class UnixDateTimeConverter : public DateTimeConverterBase {
public:
    UnixDateTimeConverter() = default;
    explicit UnixDateTimeConverter(bool allowPreEpoch) : allow_pre_epoch_(allowPreEpoch) {}

    /// Whether dates before 1970 are allowed. The default is false.
    [[nodiscard]] bool AllowPreEpoch() const noexcept { return allow_pre_epoch_; }
    void AllowPreEpoch(bool value) noexcept { allow_pre_epoch_ = value; }

protected:
    void write_date(JsonWriter& writer, const DateTime& date) const override {
        std::int64_t seconds = date.ToSysTime().time_since_epoch().count();
        if (seconds < 0 && date.Fraction().count() != 0) {
            ++seconds; // towards zero
        }
        if (seconds < 0 && !allow_pre_epoch_) {
            throw JsonSerializationException::Create(
                "Cannot convert date value that is before Unix epoch of 00:00:00 UTC on 1 January 1970.",
                writer.ContainerPath(), std::nullopt);
        }
        writer.WriteValue(seconds);
    }

    std::optional<DateTime> read_date(JsonReader& reader, bool nullable, std::string_view type) const override {
        if (is_null(reader, nullable, type)) {
            return std::nullopt;
        }
        std::optional<std::int64_t> seconds;
        if (reader.TokenType() == JsonToken::Integer) {
            if (const auto* held = std::get_if<std::int64_t>(&reader.Value())) {
                seconds = *held;
            }
        } else if (reader.TokenType() == JsonToken::String) {
            seconds = detail::key_from_string<std::int64_t>(std::get<std::string>(reader.Value()));
        } else {
            detail::throw_serialization_error(
                reader, "Unexpected token parsing date. Expected Integer or String, got " +
                            ToString(reader.TokenType()) + ".");
        }
        if (!seconds) {
            detail::throw_serialization_error(reader, "Cannot convert invalid value to " + std::string(type) + ".");
        }
        if (*seconds < 0 && !allow_pre_epoch_) {
            detail::throw_serialization_error(
                reader, "Cannot convert value that is before Unix epoch of 00:00:00 UTC on 1 January 1970 to " +
                            std::string(type) + ".");
        }
        try {
            return DateTime(std::chrono::sys_seconds(std::chrono::seconds(*seconds)));
        } catch (const std::out_of_range&) {
            detail::throw_serialization_error(reader, "Cannot convert invalid value to " + std::string(type) + ".");
        }
    }

private:
    bool allow_pre_epoch_ = false;
};

/// Writes dates as JavaScript: `new Date(978307199000)`, milliseconds since
/// 1970 in UTC. Reads that, and `new Date(2000, 11, 31, 23, 59, 59, 0)`
/// with two to seven arguments, whose month counts from 0.
class JavaScriptDateTimeConverter : public DateTimeConverterBase {
protected:
    void write_date(JsonWriter& writer, const DateTime& date) const override {
        writer.WriteStartConstructor("Date");
        writer.WriteValue(
            std::int64_t{date.ToSysTime<std::chrono::milliseconds>().time_since_epoch().count()});
        writer.WriteEndConstructor();
    }

    std::optional<DateTime> read_date(JsonReader& reader, bool nullable, std::string_view type) const override {
        if (is_null(reader, nullable, type)) {
            return std::nullopt;
        }
        if (reader.TokenType() != JsonToken::StartConstructor || std::get<std::string>(reader.Value()) != "Date") {
            detail::throw_serialization_error(reader, "Unexpected token or value when parsing date. Token: " +
                                                          ToString(reader.TokenType()) + ", Value: " +
                                                          detail::describe_current_value(reader));
        }
        std::array<std::int64_t, 7> arguments{};
        std::size_t count = 0;
        while (true) {
            if (!reader.Read()) {
                detail::throw_serialization_error(reader, "Unexpected end when reading date constructor.");
            }
            if (reader.TokenType() == JsonToken::EndConstructor) {
                break;
            }
            if (reader.TokenType() == JsonToken::Comment) {
                continue;
            }
            const auto* value = std::get_if<std::int64_t>(&reader.Value());
            if (value == nullptr) {
                detail::throw_serialization_error(
                    reader, "Unexpected token when reading date constructor. Expected Integer, got " +
                                ToString(reader.TokenType()));
            }
            if (count == arguments.size()) {
                detail::throw_serialization_error(reader,
                                                  "Unexpected number of arguments when reading date constructor.");
            }
            arguments[count++] = *value;
        }
        if (count == 0) {
            detail::throw_serialization_error(reader, "Date constructor has no arguments.");
        }
        const auto date = count == 1 ? from_ticks(arguments[0]) : from_fields(arguments);
        if (!date) {
            detail::throw_serialization_error(reader, "The date constructor's arguments are not a date.");
        }
        return date;
    }

private:
    static std::optional<DateTime> from_ticks(std::int64_t ticks) {
        try {
            return DateTime(std::chrono::sys_time<std::chrono::milliseconds>(std::chrono::milliseconds(ticks)));
        } catch (const std::out_of_range&) {
            return std::nullopt;
        }
    }

    static std::optional<DateTime> from_fields(const std::array<std::int64_t, 7>& fields) {
        using namespace std::chrono;
        const auto& [y, mo, d, h, mi, s, ms] = fields;
        const auto within = [](std::int64_t value, std::int64_t min, std::int64_t max) {
            return value >= min && value <= max;
        };
        if (!within(y, 1, 9999) || !within(mo, 0, 11) || !within(d, 0, 31) || !within(h, 0, 23) ||
            !within(mi, 0, 59) || !within(s, 0, 59) || !within(ms, 0, 999)) {
            return std::nullopt;
        }
        const year_month_day date(year(static_cast<int>(y)), month(static_cast<unsigned>(mo + 1)),
                                  day(static_cast<unsigned>(d == 0 ? 1 : d)));
        if (!date.ok()) {
            return std::nullopt;
        }
        return DateTime(local_days(date) + hours(h) + minutes(mi) + seconds(s) + milliseconds(ms));
    }
};

} // namespace reflect_json
