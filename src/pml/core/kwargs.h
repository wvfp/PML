#pragma once

// ==========================================================================================================================================================================================================================================═
// PML keyword-argument parsing helpers
// ==========================================================================================================================================================================================================================================═
//
// Reusable utilities for builtins that accept :keyword (or symbol) key/value
// pairs after their positional arguments.
//
// Usage:
//   auto kwargs = parse_kwargs(args, positional_count);
//   std::string fill = kw_string(kwargs, "fill", "black");
//   int width        = kw_int(kwargs, "width", 100);
//
// ==========================================================================================================================================================================================================================================═

#include "pml/core/error.h"
#include "pml/core/types.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pml::kwargs {

using KwargsMap = std::unordered_map<std::string, Value>;

/// Lightweight view over parsed keyword arguments.
///
/// When a builtin is called through the evaluator with keyword arguments, the
/// evaluator already has them grouped in a map; this view references that map
/// directly instead of flattening and re-parsing it. When parse_kwargs has to
/// parse a flat argument vector (e.g. called via `apply`), the view owns the
/// resulting map. It converts implicitly to `const KwargsMap&` so existing
/// helpers and kw_* accessors keep working unchanged.
class ParsedKwargs {
public:
    using Map = KwargsMap;
    using const_iterator = Map::const_iterator;

    ParsedKwargs() = default;
    explicit ParsedKwargs(const Map* external) : external_(external) {}
    explicit ParsedKwargs(Map&& owned)
        : owned_(std::move(owned)), has_owned_(true) {}

    [[nodiscard]] const Map& map() const {
        if (has_owned_) return owned_;
        if (external_) return *external_;
        return empty_map();
    }

    operator const Map&() const { return map(); }

    [[nodiscard]] const_iterator find(const std::string& key) const {
        return map().find(key);
    }
    [[nodiscard]] const_iterator end() const { return map().end(); }
    [[nodiscard]] bool contains(const std::string& key) const {
        return map().contains(key);
    }
    [[nodiscard]] const Value& at(const std::string& key) const {
        return map().at(key);
    }
    [[nodiscard]] const Value& operator[](const std::string& key) const {
        auto it = map().find(key);
        if (it != map().end()) return it->second;
        static const Value nil;
        return nil;
    }
    [[nodiscard]] size_t size() const { return map().size(); }
    [[nodiscard]] bool empty() const { return map().empty(); }

private:
    [[nodiscard]] static const Map& empty_map() {
        static const Map empty;
        return empty;
    }

    const Map* external_ = nullptr;
    Map owned_;
    bool has_owned_ = false;
};

/// Thread-local hook allowing the evaluator to expose the already-parsed
/// keyword map to builtins without a flatten/re-parse round-trip.
struct ActiveKwargs {
    const KwargsMap* map = nullptr;
    const std::vector<Value>* flat_args = nullptr;
    size_t start = 0;
    ActiveKwargs* prev = nullptr;
};

[[nodiscard]] inline ActiveKwargs*& active_kwargs_frame() {
    thread_local ActiveKwargs* head = nullptr;
    return head;
}

/// RAII scope installing an ActiveKwargs frame for the duration of a call.
class ActiveKwargsScope {
public:
    ActiveKwargsScope(const KwargsMap* map,
                      const std::vector<Value>* flat_args,
                      size_t start) {
        frame_.map = map;
        frame_.flat_args = flat_args;
        frame_.start = start;
        frame_.prev = active_kwargs_frame();
        active_kwargs_frame() = &frame_;
    }
    ~ActiveKwargsScope() { active_kwargs_frame() = frame_.prev; }
    ActiveKwargsScope(const ActiveKwargsScope&) = delete;
    ActiveKwargsScope& operator=(const ActiveKwargsScope&) = delete;

private:
    ActiveKwargs frame_;
};

/// Convert a Value to an optional string.  Accepts string, symbol, keyword,
/// int64_t, and double alternatives (numbers are converted with std::to_string).
[[nodiscard]] inline std::optional<std::string> value_to_opt_string(
    const Value& v)
{
    if (const auto* s = v.as_string()) return *s;
    if (const auto* sym = v.as_symbol()) return sym->name;
    if (const auto* kw = v.as_keyword()) return kw->name;
    if (v.is_int()) return std::to_string(v.int_val());
    if (v.is_double()) return std::to_string(v.double_val());
    return std::nullopt;
}

/// Convert a Value to a string, returning an error if it cannot be represented
/// as a string.
[[nodiscard]] inline Result<std::string> value_to_string_req(const Value& v)
{
    auto s = value_to_opt_string(v);
    if (s.has_value()) return std::move(*s);
    return std::unexpected(
        type_error("expected a string, got " + value_to_string(v)));
}

/// Parse keyword arguments from `args` starting at index `start`.
/// Key/value pairs may use either Keyword (`:fill`) or Symbol (`fill`) keys.
[[nodiscard]] inline ParsedKwargs parse_kwargs(
    const std::vector<Value>& args, size_t start)
{
    if (const ActiveKwargs* active = active_kwargs_frame()) {
        if (active->map && active->flat_args == &args &&
            active->start == start) {
            return ParsedKwargs(active->map);
        }
    }
    KwargsMap result;
    if (start < args.size()) {
        result.reserve((args.size() - start + 1) / 2);
    }
    for (size_t i = start; i + 1 < args.size(); i += 2) {
        if (const auto* kw = args[i].as_keyword()) {
            result[kw->name] = args[i + 1];
        } else if (const auto* sym = args[i].as_symbol()) {
            result[sym->name] = args[i + 1];
        } else {
            break;
        }
    }
    return ParsedKwargs(std::move(result));
}

/// Extract a string keyword argument, falling back to `default_val`.
[[nodiscard]] inline std::string kw_string(
    const std::unordered_map<std::string, Value>& kwargs,
    const std::string& key,
    const std::string& default_val)
{
    auto it = kwargs.find(key);
    if (it == kwargs.end()) return default_val;
    return value_to_opt_string(it->second).value_or(default_val);
}

/// Extract an integer keyword argument, falling back to `default_val`.
[[nodiscard]] inline int kw_int(
    const std::unordered_map<std::string, Value>& kwargs,
    const std::string& key,
    int default_val)
{
    auto it = kwargs.find(key);
    if (it == kwargs.end()) return default_val;
    if (it->second.is_int()) {
        return static_cast<int>(it->second.int_val());
    }
    return default_val;
}

/// Extract a floating-point keyword argument, falling back to `default_val`.
[[nodiscard]] inline double kw_double(
    const std::unordered_map<std::string, Value>& kwargs,
    const std::string& key,
    double default_val)
{
    auto it = kwargs.find(key);
    if (it == kwargs.end()) return default_val;
    if (it->second.is_double()) {
        return it->second.double_val();
    }
    if (it->second.is_int()) {
        return static_cast<double>(it->second.int_val());
    }
    return default_val;
}

/// Extract a boolean keyword argument, falling back to `default_val`.
/// Accepts: the keyword `true`, non-zero int/double as true.
[[nodiscard]] inline bool kw_bool(
    const std::unordered_map<std::string, Value>& kwargs,
    const std::string& key,
    bool default_val)
{
    auto it = kwargs.find(key);
    if (it == kwargs.end()) return default_val;
    if (const auto* kw = it->second.as_keyword()) {
        return kw->name == "true";
    }
    if (it->second.is_int()) return it->second.int_val() != 0;
    if (it->second.is_double()) return it->second.double_val() != 0.0;
    return default_val;
}

}  // namespace pml::kwargs
