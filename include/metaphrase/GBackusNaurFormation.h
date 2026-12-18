#pragma once

#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <span>
#include <tuple>
#include <concepts>
#include <meta>
#include <variant>
#include <format>
#include <iostream>
#include <functional>
#include <ranges>
#include <vector>
#include <map>
#include <typeindex>
#include <cmath>
#include <stack>
#include <algorithm>
#include <utility>
#include <format>
#include <contracts>

#include "cairns/fixed_string.h"
#include "cairns/fixed_map.h"
#include "cairns/fixed_stack.h"
#include "cairns/fixed_accumulator.h"
#include "cairns/graph_printer.h"

#include <cairns/dfs.h>
#include <type_traits>

namespace sylvanmats::metaphrase{

    template <size_t N>
    constexpr void append_regex_as_gbnf(cairns::fixed_string<N>& out, std::u8string_view pattern) {
        size_t i = 0;
        if (!pattern.empty() && pattern[i] == u8'^') {
            i++;
        }

        size_t length = pattern.size();
        if (length > 0 && pattern[length - 1] == u8'$') {
            length--;
        }

        bool in_brackets = false;
        while (i < length) {
            const char c = static_cast<char>(pattern[i]);

            if (c == '[' && (i == 0 || pattern[i - 1] != u8'\\')) {
                in_brackets = true;
                out += c;
                i++;
                continue;
            }

            if (c == ']' && in_brackets && (i == 0 || pattern[i - 1] != u8'\\')) {
                in_brackets = false;
                out += c;
                i++;
                continue;
            }

            if (in_brackets) {
                out += c;
                i++;
                continue;
            }

            if (i + 2 < length && c == '(' && pattern[i + 1] == u8'?' && pattern[i + 2] == u8':') {
                out += " ( ";
                i += 3;
                continue;
            }

            if (c == '\\' && i + 1 < length) {
                char next = static_cast<char>(pattern[i + 1]);
                if (next == 'd')      { out += "[0-9]"; i += 2; continue; }
                if (next == 'w')      { out += "[a-zA-Z0-9_]"; i += 2; continue; }
                if (next == 's')      { out += "[ \\t\\n\\r]"; i += 2; continue; }

                // Escaped literal character (e.g. \. or \- or \+) -> quoted GBNF literal
                out += " \"";
                if (next == '"' || next == '\\') {
                    out += '\\'; // Escape quote or backslash inside GBNF double quotes
                }
                out += next;
                out += "\" ";
                i += 2;
                continue;
            }

            if (c == '+' || c == '*' || c == '?' || c == '(' || c == ')' || c == '|') {
                out += c;
                i++;
                continue;
            }

            out += " \"";
            out += c;
            out += "\" ";
            i++;
        }
    }

    template <size_t N>
    constexpr void append_regex_as_quoted_gbnf(cairns::fixed_string<N>& out, std::u8string_view pattern) {
        out += "\"\\\"\" ";
        append_regex_as_gbnf(out, pattern);
        out += " \"\\\"\"";
    }

// Layout descriptors
    enum OBJECT_TYPE{
        JSON_META_ROOT,
        JSON_ROOT,
        JSON_OBJECT,
        JSON_ARRAY,
        JSON_STRING,
        JSON_NUMBER,
        JSON_INTEGER,
        JSON_BOOLEAN,
        PAIR_VALUE,
        JSON_NULL,
        GBNF_PROPERTY_SLICE,
        GBNF_PATTERN_KEY,
        GBNF_ITEM_BLOCK
    };

    enum SCHEMA_TYPE : uint8_t {
        SCHEMA_TYPE_ANY     = 0,
        SCHEMA_TYPE_NULL    = 1 << 0, // "null"
        SCHEMA_TYPE_BOOLEAN = 1 << 1, // "boolean"
        SCHEMA_TYPE_OBJECT  = 1 << 2, // "object"
        SCHEMA_TYPE_ARRAY   = 1 << 3, // "array"
        SCHEMA_TYPE_NUMBER  = 1 << 4, // "number"
        SCHEMA_TYPE_STRING  = 1 << 5, // "string"
        SCHEMA_TYPE_INTEGER = 1 << 6, // "integer"
    };

    constexpr SCHEMA_TYPE operator|(SCHEMA_TYPE a, SCHEMA_TYPE b) noexcept {
        return static_cast<SCHEMA_TYPE>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
    }

    constexpr SCHEMA_TYPE& operator|=(SCHEMA_TYPE& a, SCHEMA_TYPE b) noexcept {
        a = a | b;
        return a;
    }

    constexpr bool has_type(SCHEMA_TYPE mask, SCHEMA_TYPE flag) noexcept {
        return (static_cast<uint8_t>(mask) & static_cast<uint8_t>(flag)) != 0;
    }

    enum SCHEMA_CONTEXT : size_t {
        MODE_SCHEMA,     // Keywords active (type, properties)
        MODE_DATAKEY,    // Keywords suspended, treat keys as literal string fragments
        MODE_REGEXKEY,   // Keywords suspended, treat keys as regex token rules
        MODE_SYMBOLDEF   // Keys are internal references (under $defs)
    };

    enum EDGE_KIND : size_t {
        EDGE_KIND_NONE=0,
        EDGE_KIND_AST=1,
        EDGE_KIND_PATTERN_PROPERTIES=2,
        EDGE_KIND_PROPERTIES=3,
        EDGE_KIND_ADDITIONAL_PROPERTIES=4,
        EDGE_KIND_DEFINITIONS=5,
        EDGE_KIND_REF=6,
        EDGE_KIND_REQUIRED=7,
        EDGE_KIND_TYPE=8,
        EDGE_KIND_ITEMS=9,
        EDGE_KIND_PREFIX_ITEMS=10,
        EDGE_KIND_ENUM=11,
        EDGE_KIND_ONEOF=12,
        EDGE_KIND_ANYOF=13,
        EDGE_KIND_ALLOF=14,
        EDGE_KIND_DEFAULT=15,
        EDGE_KIND_ANCHOR=16,
        EDGE_KIND_DYNAMIC_ANCHOR=17,
        EDGE_KIND_DYNAMIC_REF=18,
        EDGE_KIND_VOCABULARY=19,
        EDGE_KIND_COMMENT=20,
        EDGE_KIND_NOT=21,
        EDGE_KIND_IF=22,
        EDGE_KIND_THEN=23,
        EDGE_KIND_ELSE=24,
        EDGE_KIND_DEPENDENT_SCHEMAS=25,
        EDGE_KIND_DEPENDENT_REQUIRED=26,
        EDGE_KIND_CONTAINS=27,
        EDGE_KIND_PROPERTY_NAMES=28,
        EDGE_KIND_UNEVALUATED_ITEMS=29,
        EDGE_KIND_UNEVALUATED_PROPERTIES=30,
        EDGE_KIND_MIN_ITEMS=31,
        EDGE_KIND_MAX_ITEMS=32,
        EDGE_KIND_UNIQUE_ITEMS=33,
        EDGE_KIND_MIN_LENGTH=34,
        EDGE_KIND_MAX_LENGTH=35,
        EDGE_KIND_PATTERN=36,
        EDGE_KIND_FORMAT=37,
        EDGE_KIND_MINIMUM=38,
        EDGE_KIND_MAXIMUM=39,
        EDGE_KIND_EXCLUSIVE_MINIMUM=40,
        EDGE_KIND_EXCLUSIVE_MAXIMUM=41,
        EDGE_KIND_MULTIPLE_OF=42,
        EDGE_KIND_CONST=43,
        EDGE_KIND_TITLE=44,
        EDGE_KIND_DESCRIPTION=45,
        EDGE_KIND_EXAMPLES=46,
        EDGE_KIND_READ_ONLY=47,
        EDGE_KIND_WRITE_ONLY=48,
        EDGE_KIND_DEPRECATED=49,
        EDGE_KIND_CONTENT_MEDIA_TYPE=50,
        EDGE_KIND_CONTENT_ENCODING=51,
        EDGE_KIND_CONTENT_SCHEMA=52,
        EDGE_KIND_SCHEMA=53,
        EDGE_KIND_ID=54,
        EDGE_KIND_ADDITIONAL_ITEMS=55,
        EDGE_KIND_DEPENDENCIES=56,
        EDGE_KIND_MIN_CONTAINS=58,
        EDGE_KIND_MAX_CONTAINS=59,
        EDGE_KIND_MIN_PROPERTIES=61,
        EDGE_KIND_MAX_PROPERTIES=62,
        
    };

    struct property_sort_entry {
        size_t edge_idx = 0;
        size_t v_node   = 0;
        bool is_required = false;
    };

    struct source_location {
        size_t offset = 0;
        size_t length = 0;
    };

    struct enum_literal {
        std::u8string_view text{};
        bool is_string = false;
    };

    struct jobject{
        [[=cairns::skip_print{}]] OBJECT_TYPE obj_type = OBJECT_TYPE::JSON_OBJECT;
        [[=cairns::skip_print{}]] SCHEMA_CONTEXT context=SCHEMA_CONTEXT::MODE_SCHEMA;
        [[=cairns::skip_print{}]] size_t id=0;
        [[=cairns::skip_print{}]] size_t parent_id=0;
        std::u8string_view key{};
        std::u8string_view value{};
        [[=cairns::skip_print{}]] size_t depth=0;
        //[[=cairns::skip_print{}]] source_location object_source_location;
        
        // --- Direct GBNF Grammar Properties ---
        bool is_ref=false;
        [[=cairns::print_label{"req"}]] bool is_required = false;               // Marked true when named in parent's "required" array
        [[=cairns::print_bool_when{false}, =cairns::print_label{"closed"}]] bool additional_properties = true;      // Set false by "additionalProperties": false
        bool additional_items = true;
        [[=cairns::print_label{"type"}, =cairns::bitmask_enum{}]] SCHEMA_TYPE type_mask = SCHEMA_TYPE::SCHEMA_TYPE_ANY;
        [[=cairns::skip_print{}]]std::optional<size_t> min_items{};                   // Array lower bound ("minItems")
        [[=cairns::skip_print{}]]std::optional<size_t> max_items{};
        std::optional<size_t> min_length{};                  // String lower bound ("minLength")
        std::optional<size_t> max_length{}; // String upper bound ("maxLength")
        std::u8string_view pattern{};           // Regex constraint ("pattern" or "format")
        std::u8string_view format{};
        std::u8string_view const_value{};
        [[=cairns::skip_print{}]]cairns::fixed_stack<enum_literal, 32> enum_values{};
        [[=cairns::skip_print{}]] size_t rule_id = 0; // Target vertex ID used in `property-slice-<rule_id>` / `pattern-key-<rule_id>`
        bool is_array=false;
        [[=cairns::skip_print{}]] bool is_sliced = false;
        size_t enum_count = 0;
        bool enum_overflow = false;
        std::optional<double> minimum{};
        std::optional<double> maximum{};
        bool exclusive_min = false;
        bool exclusive_max = false;
        bool has_contains = false;
        [[=cairns::skip_print{}]]std::optional<size_t> min_properties{};
        [[=cairns::skip_print{}]]std::optional<size_t> max_properties{};
        [[=cairns::skip_print{}]]std::u8string_view anchor{};

        constexpr void append_enum_literal(std::u8string_view literal, bool is_string) noexcept {
            if (enum_values.size() < 32) {
                enum_values.emplace(literal, is_string);
            } else {
                enum_overflow = true;
            }
        }
    };

    // Helper to keep track of traversal state without recursion
    struct DFSState {
        size_t vertex_id;
        size_t current_edge_idx; // Tracks which outgoing edge we are processing
        size_t target_rule_slot;
    };

    struct gbnf_tail_features {
        bool needs_email     = false;
        bool needs_uri       = false;
        bool needs_date_time = false;
    };

struct object_scope_frame {
    size_t vertex_id = 0;
    size_t depth = 0;
    EDGE_KIND edge_kind = EDGE_KIND::EDGE_KIND_AST;
    SCHEMA_CONTEXT context = SCHEMA_CONTEXT::MODE_SCHEMA;
    bool is_schema_object = true;
    bool is_array = false;
};

struct pending_required_entry {
    size_t owner_vertex_id = 0;
    std::u8string_view key{};
};

struct array_emit_state {
    size_t item_start = 0;
    size_t prefix_count = 0;
    bool has_items_child = false;
    std::optional<size_t> min_items{};
    std::optional<size_t> max_items{};
    size_t contains_start = 0, contains_end = 0;
    bool has_contains = false;
};

template <size_t AccumulatorSize, size_t MaxDepth = 128>
struct gbnf_emitter {
    std::span<const std::tuple<size_t, jobject>> vertices{};
    cairns::fixed_string<AccumulatorSize> out{};
    gbnf_tail_features tail_features{};

    struct prop_span {
        size_t start = 0;
        size_t end = 0;
    };

struct object_emit_state {
    size_t prop_count = 0;
    bool has_required_before = false;
    bool has_add_prop_schema = false;
    size_t add_prop_start = 0;
    size_t props_start = 0;
    size_t current_opt_start = 0;
    std::array<prop_span, 128> opt_spans{};
    size_t opt_count = 0;
    size_t prop_name_start = 0, prop_name_end = 0;
    bool has_prop_names = false;
};

    cairns::fixed_stack<object_emit_state, MaxDepth> obj_stack{};
    cairns::fixed_stack<array_emit_state, MaxDepth> array_stack{};
    cairns::fixed_stack<size_t, MaxDepth> combinator_stack{};
    cairns::fixed_stack<EDGE_KIND, MaxDepth> edge_stack{};

    EDGE_KIND incoming_edge = EDGE_KIND::EDGE_KIND_NONE;
    size_t span_start = 0;

    constexpr void emit_string_constraint(const jobject& obj) noexcept {
        if (!obj.const_value.empty()) {
            out += "\"\\\"";
            out += obj.const_value;
            out += "\\\"\"";
        } else if (!obj.pattern.empty()) {
            append_regex_as_quoted_gbnf(out, obj.pattern);
        } else if (!obj.format.empty()) {
            out += resolve_string_rule(obj.format);
        } else if (obj.min_length.has_value() || obj.max_length.has_value()) {
            out += "\"\\\"\" [^\"\\\\]{";
            out.append_uint(obj.min_length.value_or(0));
            out += ",";
            if (obj.max_length.has_value()) {
                out.append_uint(*obj.max_length);
            }
            out += "} \"\\\"\"";
        } else {
            out += "string";
        }
    };

    constexpr std::string_view resolve_string_rule(std::u8string_view fmt) noexcept {
        if (fmt == u8"email") {
            tail_features.needs_email = true;
            return "format-email";
        }
        if (fmt == u8"uri") {
            tail_features.needs_uri = true;
            return "format-uri";
        }
        if (fmt == u8"date-time") {
            tail_features.needs_date_time = true;
            return "format-date-time";
        }
        return "string";
    }

    constexpr void emit_primitive_type(const jobject& obj) noexcept {
        if (!obj.const_value.empty()) {
            out += "\"\\\"";
            out += obj.const_value;
            out += "\\\"\"";
            return;
        }
        if (!obj.enum_values.empty() && !obj.enum_overflow) {
            if (obj.enum_values.size() > 1) out += "( ";
            for (size_t i = 0; i < obj.enum_values.size(); ++i) {
                if (i > 0) out += " | ";
                if (obj.enum_values[i].is_string) {
                    out += "\"\\\"";
                    out += obj.enum_values[i].text;
                    out += "\\\"\"";
                } else {
                    out += "\"";
                    out += obj.enum_values[i].text;
                    out += "\"";
                }
            }
            if (obj.enum_values.size() > 1) out += " )";
            return;
        }

        emit_primitive_mask(obj, static_cast<uint8_t>(obj.type_mask));
    }

    constexpr size_t count_digits(size_t v) noexcept {
        size_t d = 1;
        while (v >= 10) { v /= 10; ++d; }
        return d;
    }

    constexpr void emit_integer_constraint(const jobject& obj) noexcept {
        const bool non_negative = obj.minimum.has_value() &&
            (*obj.minimum > 0.0 || (*obj.minimum == 0.0 && !obj.exclusive_min));
        const bool strictly_positive = obj.minimum.has_value() &&
            (*obj.minimum > 0.0 || (*obj.minimum == 0.0 && obj.exclusive_min));

        if (!non_negative) {
            out += "\"-\"? integer";
            return;
        }

        if (obj.maximum.has_value() && *obj.maximum >= 1.0) {
            size_t max_int = static_cast<size_t>(*obj.maximum);
            if (obj.exclusive_max && max_int > 0) --max_int;
            size_t max_d = count_digits(max_int);
            if (strictly_positive) {
                out += "[1-9]";
                if (max_d > 1) {
                    out += " [0-9]{0,";
                    out.append_uint(max_d - 1);
                    out += "}";
                }
            } else {
                out += "[0-9]{1,";
                out.append_uint(max_d);
                out += "}";
            }
        } else if (strictly_positive) {
            out += "[1-9] [0-9]*";
        } else {
            out += "integer";
        }
    }

    constexpr void emit_number_constraint(const jobject& obj) noexcept {
        const bool non_negative = obj.minimum.has_value() &&
            (*obj.minimum > 0.0 || (*obj.minimum == 0.0 && !obj.exclusive_min));
        if (!non_negative) {
            out += "\"-\"? number";
        } else {
            out += "number";
        }
    }

    constexpr void emit_primitive_mask(const jobject& obj, uint8_t mask) noexcept {
        bool first = true;
        size_t count = 0;
        for (uint8_t bit : {SCHEMA_TYPE_STRING, SCHEMA_TYPE_NUMBER, SCHEMA_TYPE_INTEGER, SCHEMA_TYPE_BOOLEAN, SCHEMA_TYPE_NULL}) {
            if (mask & bit) ++count;
        }
        if (count > 1) out += "( ";
        if (mask & SCHEMA_TYPE_STRING)  { if (!first) out += " | "; emit_string_constraint(obj); first = false; }
        if (mask & SCHEMA_TYPE_NUMBER)  { if (!first) out += " | "; emit_number_constraint(obj);                           first = false; }
        if (mask & SCHEMA_TYPE_INTEGER) { if (!first) out += " | "; emit_integer_constraint(obj);                          first = false; }
        if (mask & SCHEMA_TYPE_BOOLEAN) { if (!first) out += " | "; out += "boolean";            first = false; }
        if (mask & SCHEMA_TYPE_NULL)    { if (!first) out += " | "; out += "null";               first = false; }
        if (count > 1) out += " )";
    }

    template <typename VertexTuple>
    constexpr void on_enter(size_t u, const VertexTuple& v_data, size_t child_count) noexcept {
        if (u == 0) return;
        const auto& obj = std::get<1>(v_data);

        // If intermediate "properties" wrapper vertex is still in AST, pass through transparently
        if (incoming_edge == EDGE_KIND::EDGE_KIND_PROPERTIES && obj.key == u8"properties") {
            edge_stack.push(incoming_edge);
            return;
        }


        // Treat children of a "properties" wrapper vertex as direct object properties
        const bool is_property = (incoming_edge == EDGE_KIND::EDGE_KIND_PROPERTIES);
        edge_stack.push(incoming_edge);

        if ((incoming_edge == EDGE_KIND::EDGE_KIND_ONEOF || incoming_edge == EDGE_KIND::EDGE_KIND_ANYOF || incoming_edge == EDGE_KIND::EDGE_KIND_ALLOF) &&
            !combinator_stack.empty()) {
            size_t& branch_idx = combinator_stack.back();
            out += (branch_idx == 0) ? "( " : " | ";
            ++branch_idx;
        }

        if (combinator_stack.size() < MaxDepth) {
            combinator_stack.push(0);
        }

        // 1. Top-level GBNF production header (direct child of silent #0 ROOT)
        if (obj.parent_id == 0) {
            if (obj.obj_type == GBNF_PROPERTY_SLICE) {
                out += "property-slice-";
                out.append_uint(obj.rule_id);
                out += " ::= \"\\\"";
                out += obj.key;
                out += "\\\"\" ws \":\" ws ";
            }
            else if (obj.obj_type == GBNF_PATTERN_KEY) {
                out += "pattern-key-";
                out.append_uint(obj.rule_id);
                out += " ::= ";
                append_regex_as_quoted_gbnf(out, obj.key);
                out += " ws \":\" ws ";
            }
            else if (obj.obj_type == GBNF_ITEM_BLOCK) {
                out += "item-block-";
                out.append_uint(obj.rule_id);
                out += " ::= ";
            }
            else{
                if(obj.obj_type==JSON_META_ROOT){
                    out += std::u8string_view(u8"meta");
                }
                else
                    out += obj.key.empty() ? std::u8string_view(u8"root") : obj.key;
                out += " ::= ";
            }
        }

        // 2. Object property key & separator
        if (is_property && !obj_stack.empty()) {
            auto& st = obj_stack.back();
            if (obj.is_required) {
                st.has_required_before = true;
                if (st.prop_count > 0) {
                    out += "\",\" ws ";
                }
            } else if (st.has_required_before) {
                out += "( ";
                if (st.prop_count > 0) {
                    out += "\",\" ws ";
                }
            } else {
                // Object has NO required properties yet -> record raw span without `( ` or leading comma
                st.current_opt_start = out.size();
            }
            out += "\"\\\"";
            out += obj.key;
            out += "\\\"\" ws \":\" ws ";
            st.prop_count++;
        }

        if (incoming_edge == EDGE_KIND::EDGE_KIND_PREFIX_ITEMS && !array_stack.empty()) {
            if (array_stack.back().prefix_count > 0) {
                out += " \",\" ws ";
            }
            array_stack.back().prefix_count++;
        }

        if (incoming_edge == EDGE_KIND::EDGE_KIND_ITEMS && !array_stack.empty()) {
            array_stack.back().has_items_child = true;
        }

        if (incoming_edge == EDGE_KIND::EDGE_KIND_ADDITIONAL_PROPERTIES && !obj_stack.empty()) {
            auto& st = obj_stack.back();
            st.has_add_prop_schema = true;
            out += (st.prop_count > 0) ? "( \",\" ws string ws \":\" ws " : "( string ws \":\" ws ";
            st.add_prop_start = out.size();
        }

        // 3. $ref edge emits target rule name directly
        if (incoming_edge == EDGE_KIND::EDGE_KIND_REF|| obj.is_ref) {
            out += obj.value.empty() ? obj.key : obj.value;
            return;
        }

        // 4. Node body by schema type (only emit "value" if leaf with no child edges!)
        const uint8_t prim_bits = static_cast<uint8_t>(obj.type_mask) & ~(SCHEMA_TYPE_OBJECT | SCHEMA_TYPE_ARRAY);

        if (has_type(obj.type_mask, SCHEMA_TYPE_OBJECT)) {
            if (prim_bits != 0) {
                out += "( ";
            }
            if (child_count == 0 && obj.additional_properties) {
                // Open object with no declared properties -> delegate directly to built-in `object` rule
                out += "object";
                if (prim_bits != 0) {
                    out += " | ";
                    emit_primitive_mask(obj, prim_bits);
                    out += " )";
                }
            } else {
                out += "\"{\" ws ";
                obj_stack.emplace(0, false, false, 0, out.size(), prim_bits != 0);
            }
        } else if (has_type(obj.type_mask, SCHEMA_TYPE_ARRAY)) {
            const uint8_t prim_bits = static_cast<uint8_t>(obj.type_mask) & ~(SCHEMA_TYPE_OBJECT | SCHEMA_TYPE_ARRAY);
            if (prim_bits != 0) out += "( ";
            out += "\"[\" ws ";
            const size_t min_i = obj.min_items.value_or(0);
            const bool allow_empty = (min_i == 0) && !obj.has_contains && (!obj.max_items.has_value() || *obj.max_items > 0);
            if (obj.additional_items && allow_empty) {
                out += "( ";
            }
            array_stack.emplace(out.size(), size_t{0}, false, obj.min_items, obj.max_items);
        } else if (!obj.enum_values.empty() || obj.type_mask != SCHEMA_TYPE_ANY || child_count == 0) {
            emit_primitive_type(obj);
        }
    }

    template <typename EdgeTuple>
    constexpr cairns::dfs_control on_edge(
        size_t u, size_t v, const EdgeTuple& e_data,
        size_t /*edge_idx*/, size_t /*total_edges*/
    ) noexcept {
        incoming_edge = std::get<2>(e_data);
        if (incoming_edge == EDGE_KIND_ALLOF || incoming_edge == EDGE_KIND_IF || incoming_edge == EDGE_KIND_THEN || incoming_edge == EDGE_KIND_ELSE || incoming_edge == EDGE_KIND_DEPENDENT_REQUIRED || incoming_edge == EDGE_KIND_NOT
                ) {
            return cairns::dfs_control::prune_branch;
        }
        if (incoming_edge == EDGE_KIND_PROPERTIES && u < vertices.size() &&
            std::get<1>(vertices[u]).type_mask == SCHEMA_TYPE_ANY) {
            return cairns::dfs_control::prune_branch;
        }
        if (incoming_edge == EDGE_KIND_CONTAINS && !array_stack.empty()) {
            array_stack.back().contains_start = out.size();
        } else if (incoming_edge == EDGE_KIND_PROPERTY_NAMES && !obj_stack.empty()) {
            obj_stack.back().prop_name_start = out.size();
        }
        if (incoming_edge == EDGE_KIND::EDGE_KIND_PROPERTIES &&
            v < vertices.size() && std::get<1>(vertices[v]).is_sliced &&
            !obj_stack.empty()) {
            auto& st = obj_stack.back();
            st.current_opt_start = out.size();
            out += "property-slice-";
            out.append_uint(v);
            if (st.opt_count < 128) {
                st.opt_spans[st.opt_count++] = prop_span{st.current_opt_start, out.size()};
            }
            st.prop_count++;
            return cairns::dfs_control::prune_branch;
        }
        if(std::get<2>(e_data) == EDGE_KIND_PATTERN_PROPERTIES){
            if (!obj_stack.empty() && obj_stack.back().prop_count > 0) {
                out += "( \",\" ws ";
            } else {
                out += "( ";
            }
            out += "pattern-key-";
            out.append_uint(v);
            out += " ( \",\" ws pattern-key-";
            out.append_uint(v);
            out += " )* )?";
            if (!obj_stack.empty()) {
                obj_stack.back().prop_count++;
            }
            return cairns::dfs_control::prune_branch;
        }
        if(std::get<2>(e_data) == EDGE_KIND_PATTERN_PROPERTIES){
            return cairns::dfs_control::prune_branch;
        }
        if(std::get<2>(e_data) == EDGE_KIND_ITEMS){
            const auto& target = std::get<1>(vertices[v]);
            if (!target.is_ref && has_type(target.type_mask, SCHEMA_TYPE_OBJECT)) {
                out += "item-block-";
                out.append_uint(v);
                return cairns::dfs_control::prune_branch;
            }
        }
        return cairns::dfs_control::continue_dfs;
    }

    template <typename VertexTuple>
    constexpr void on_exit(size_t u, const VertexTuple& v_data, size_t child_count) noexcept {
        if (u == 0) return;
        const auto& obj = std::get<1>(v_data);

        EDGE_KIND entered_via = EDGE_KIND::EDGE_KIND_NONE;
        if (!edge_stack.empty()) {
            entered_via = edge_stack.back();
            edge_stack.pop();
        }

        if (entered_via == EDGE_KIND::EDGE_KIND_PROPERTY_NAMES && !obj_stack.empty()) {
            obj_stack.back().prop_name_end = out.size();
            obj_stack.back().has_prop_names = true;
        } else if (entered_via == EDGE_KIND::EDGE_KIND_CONTAINS && !array_stack.empty()) {
            array_stack.back().contains_end = out.size();
            array_stack.back().has_contains = true;
        }
        
        if (!combinator_stack.empty()) {
            size_t branches = combinator_stack.back();
            combinator_stack.pop();
            if (branches > 0) {
                out += " )";
            }
        }

        if(entered_via == EDGE_KIND_PATTERN_PROPERTIES)return;
        if (entered_via == EDGE_KIND_CONTAINS && !array_stack.empty()) {
            array_stack.back().contains_end = out.size();
            array_stack.back().has_contains = true;
        } else if (entered_via == EDGE_KIND_PROPERTY_NAMES && !obj_stack.empty()) {
            obj_stack.back().prop_name_end = out.size();
            obj_stack.back().has_prop_names = true;
        }
        // Close object or array container
        if (has_type(obj.type_mask, SCHEMA_TYPE_OBJECT)) {
            if (!(child_count == 0 && obj.additional_properties)) {
                if (!obj_stack.empty()) {
                object_emit_state& st = obj_stack.back();
                if (st.has_add_prop_schema && st.add_prop_start <= out.size()) {
                    if (obj.min_properties.has_value() || obj.max_properties.has_value()) {
                        const size_t min_p = obj.min_properties.value_or(0);
                        const bool has_max_p = obj.max_properties.has_value();
                        const size_t max_p = obj.max_properties.value_or(0);

                        cairns::fixed_string<512> val_buf{};
                        val_buf += out.view().substr(st.add_prop_start, out.size() - st.add_prop_start);
                        cairns::fixed_string<512> key_buf{};
                        if (st.has_prop_names && st.prop_name_end > st.prop_name_start) {
                            key_buf += out.view().substr(st.prop_name_start, st.prop_name_end - st.prop_name_start);
                            out.length = st.prop_name_start;
                        } else {
                            key_buf += "string";
                            out.length = st.props_start;
                        }

                        if (has_max_p && max_p == 0) {
                            // maxProperties: 0 -> empty object "{}"
                        } else if (min_p == 0) {
                            out += "( ";
                            out += key_buf.view();
                            out += " ws \":\" ws ";
                            out += val_buf.view();
                            for (size_t k = 1; k < max_p; ++k) {
                                out += " ( \",\" ws ";
                                out += key_buf.view();
                                out += " ws \":\" ws ";
                                out += val_buf.view();
                                out += " )?";
                            }
                            out += " )?";
                        } else {
                            out += key_buf.view();
                            out += " ws \":\" ws ";
                            out += val_buf.view();
                            for (size_t k = 1; k < min_p; ++k) {
                                out += " \",\" ws ";
                                out += key_buf.view();
                                out += " ws \":\" ws ";
                                out += val_buf.view();
                            }
                            if (!has_max_p) {
                                out += " ( \",\" ws ";
                                out += key_buf.view();
                                out += " ws \":\" ws ";
                                out += val_buf.view();
                                out += " )*";
                            } else {
                                for (size_t k = min_p; k < max_p; ++k) {
                                    out += " ( \",\" ws ";
                                    out += key_buf.view();
                                    out += " ws \":\" ws ";
                                    out += val_buf.view();
                                    out += " )?";
                                }
                            }
                        }
                    } else {
                        cairns::fixed_string<512> val_buf{};
                        val_buf += out.view().substr(st.add_prop_start, out.size() - st.add_prop_start);

                        cairns::fixed_string<512> key_buf{};
                        if (st.has_prop_names && st.prop_name_end > st.prop_name_start) {
                            key_buf += out.view().substr(st.prop_name_start, st.prop_name_end - st.prop_name_start);
                            out.length = st.prop_name_start;
                            out += "( ";
                            out += key_buf.view();
                            out += " ws \":\" ws ";
                            out += val_buf.view();
                        } else {
                            key_buf += "string";
                        }

                        out += " ( \",\" ws ";
                        out += key_buf.view();
                        out += " ws \":\" ws ";
                        out += val_buf.view();
                        out += " )* )?";
                    }
                }

                    if (!st.has_required_before && st.opt_count > 0) {
                        cairns::fixed_string<AccumulatorSize> tmp{};
                        const size_t n = st.opt_count;
                        if (n <= 8) {
                            // Suffix cascade: ( P0 ( "," ws P1 )? ( "," ws P2 )? | P1 ( "," ws P2 )? | P2 )?
                            tmp += "( ";
                            for (size_t i = 0; i < n; ++i) {
                                if (i > 0) tmp += " | ";
                                auto sp0 = st.opt_spans[i];
                                tmp += out.view().substr(sp0.start, sp0.end - sp0.start);
                                for (size_t j = i + 1; j < n; ++j) {
                                    auto spj = st.opt_spans[j];
                                    tmp += "( \",\" ws ";
                                    tmp += out.view().substr(spj.start, spj.end - spj.start);
                                    tmp += " )?";
                                }
                            }
                            tmp += " )?";
                        } else {
                            // Linear O(N) alternation for large all-optional schemas (package.json, csl-data.json)
                            tmp += "( ( ";
                            for (size_t i = 0; i < n; ++i) {
                                if (i > 0) tmp += " | ";
                                auto sp = st.opt_spans[i];
                                tmp += out.view().substr(sp.start, sp.end - sp.start);
                            }
                            if (obj.additional_properties && !st.has_add_prop_schema) {
                                tmp += " | string ws \":\" ws value";
                            }
                            tmp += " ) ( \",\" ws ( ";
                            for (size_t i = 0; i < n; ++i) {
                                if (i > 0) tmp += " | ";
                                auto sp = st.opt_spans[i];
                                tmp += out.view().substr(sp.start, sp.end - sp.start);
                            }
                            if (obj.additional_properties && !st.has_add_prop_schema) {
                                tmp += " | string ws \":\" ws value";
                            }
                            tmp += " ) )* )?";
                        }
                        out.length = st.props_start;//truncate(st.props_start); // Or set length = st.props_start
                        out += tmp.view();
                    }
                    if (obj.additional_properties && !st.has_add_prop_schema && (st.has_required_before || st.opt_count <= 8)) {
                        out += (st.prop_count > 0)
                            ? " ( \",\" ws string ws \":\" ws value )*"
                            : " ( string ws \":\" ws value ( \",\" ws string ws \":\" ws value )* )?";
                    }
                    obj_stack.pop();
                }
                out += " ws \"}\"";
                const uint8_t prim_bits = static_cast<uint8_t>(obj.type_mask) & ~(SCHEMA_TYPE_OBJECT | SCHEMA_TYPE_ARRAY);
                if (prim_bits != 0) {
                    out += " | ";
                    emit_primitive_mask(obj, prim_bits);
                    out += " )";
                }
            }
        } else if (has_type(obj.type_mask, SCHEMA_TYPE_ARRAY)) {
            do {
                array_emit_state st{};
                if (!array_stack.empty()) {
                    st = array_stack.back();
                    array_stack.pop();
                }

                if (st.prefix_count > 0 && !obj.additional_items) {
                    out += " ws \"]\"";
                    break;
                }

                const size_t min_i = st.min_items.value_or(0);
                const bool has_max = st.max_items.has_value();
                const size_t max_i = st.max_items.value_or(0);

                // Edge case: maxItems: 0 -> empty array "[]"
                if (has_max && max_i == 0) {
                    out.length = st.item_start;
                    out += "\"]\"";
                    break;
                }

                // Array `contains` constraint: at least one element must match `contains`
                if (st.has_contains && st.contains_end > st.contains_start) {
                    cairns::fixed_string<1024> item_buf{};
                    if (st.has_items_child && st.contains_start > st.item_start) {
                        item_buf += out.view().substr(st.item_start, st.contains_start - st.item_start);
                    } else {
                        item_buf += "value";
                    }
                    cairns::fixed_string<1024> contains_buf{};
                    contains_buf += out.view().substr(st.contains_start, st.contains_end - st.contains_start);

                    out.length = st.item_start;
                    out += "( ";
                    out += item_buf.view();
                    out += " \",\" ws )* ";
                    out += contains_buf.view();
                    out += " ( \",\" ws ";
                    out += item_buf.view();
                    out += " )* ws \"]\"";
                    break;
                }
                // Fast path: default unbounded array (minItems == 0, no maxItems)
                if (min_i == 0 && !has_max) {
                    if (child_count == 0 || st.item_start >= out.size()) {
                        out += "value ( \",\" ws value )* )? ws \"]\"";
                    } else {
                        std::string_view item_rule = out.view().substr(st.item_start, out.size() - st.item_start);
                        out += " ( \",\" ws ";
                        out += item_rule;
                        out += " )* )? ws \"]\"";
                    }
                    break;
                }

                // Bounded path: minItems >= 1 and/or maxItems >= 1
                cairns::fixed_string<1024> item_buf{};
                if (child_count == 0 || st.item_start >= out.size()) {
                    item_buf += "value";
                } else {
                    item_buf += out.view().substr(st.item_start, out.size() - st.item_start);
                }
                out.length = st.item_start;

                if (min_i == 0) {
                    out += "( ";
                    out += item_buf.view();
                    for (size_t k = 1; k < max_i; ++k) {
                        out += " ( \",\" ws ";
                        out += item_buf.view();
                        out += " )?";
                    }
                    out += " )? ws \"]\"";
                } else {
                    out += item_buf.view();
                    for (size_t k = 1; k < min_i; ++k) {
                        out += " \",\" ws ";
                        out += item_buf.view();
                    }
                    if (!has_max) {
                        out += " ( \",\" ws ";
                        out += item_buf.view();
                        out += " )*";
                    } else {
                        for (size_t k = min_i; k < max_i; ++k) {
                            out += " ( \",\" ws ";
                            out += item_buf.view();
                            out += " )?";
                        }
                    }
                    out += " ws \"]\"";
                }
            } while (false);
            const uint8_t prim_bits = static_cast<uint8_t>(obj.type_mask) & ~(SCHEMA_TYPE_OBJECT | SCHEMA_TYPE_ARRAY);
            if (prim_bits != 0) {
                out += " | ";
                emit_primitive_mask(obj, prim_bits);
                out += " )";
            }
        }

        // Close optional property wrapper if entered via EDGE_KIND_PROPERTIES and not required
        if (entered_via == EDGE_KIND::EDGE_KIND_PROPERTIES && !obj.is_required && !obj_stack.empty()) {
            auto& st = obj_stack.back();
            if (st.has_required_before) {
                out += " )?";
            } else if (st.opt_count < 128) {
                st.opt_spans[st.opt_count++] = prop_span{st.current_opt_start, out.size()};
            }
        }

        // Terminate top-level GBNF rule line
        if (obj.parent_id == 0) {
            if ((obj.key.empty() || obj.key == u8"root") &&
                obj.obj_type != GBNF_PATTERN_KEY && obj.obj_type != GBNF_ITEM_BLOCK &&
                obj.obj_type != GBNF_PROPERTY_SLICE && obj.obj_type != JSON_META_ROOT) {
                out += " ws";
            }
            out += "\n";
        }
    }
};

    template <size_t BufferSize>
    class GBackusNaurFormation{
        private:
        static constexpr size_t MaxNodes = std::max(size_t{128}, BufferSize / 16);
        static constexpr size_t AccumulatorSize = std::max(size_t{16384}, BufferSize * 4);
        static constexpr bool debug=false;

        public:
        GBackusNaurFormation() = default;
        GBackusNaurFormation(const GBackusNaurFormation& orig) = delete;
        GBackusNaurFormation(GBackusNaurFormation&& orig) = delete;
        GBackusNaurFormation& operator=(const GBackusNaurFormation& orig) = delete;
        GBackusNaurFormation& operator=(GBackusNaurFormation&& orig) = delete;
        ~GBackusNaurFormation() = default;
        constexpr cairns::fixed_string<AccumulatorSize> operator ()(std::u8string_view jsonBuffer){
            cairns::fixed_stack<std::tuple<size_t, jobject>, MaxNodes> vertices;
            cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, MaxNodes*2> edges;
            cairns::fixed_stack<object_scope_frame, 64> parentStack;
            cairns::fixed_stack<pending_required_entry, 64> pendingRequired;

            cairns::fixed_map<std::u8string_view, size_t, MaxNodes> ref_table;

            size_t cursor = 0;
            size_t keyStart=0;
            size_t keyEnd=0;
            bool hitColon=false;
            bool hitComma=false;
            bool firstObject=true;
            cairns::fixed_accumulator<AccumulatorSize> gbnfAcc{};
            std::array<std::u8string_view, MaxNodes> rule_symbol_names{};
            vertices.emplace(0, jobject{.obj_type=JSON_META_ROOT, .context=MODE_SCHEMA, .id=0, .parent_id=0, .depth=0});
            parentStack.emplace(0, 0);
            while(cursor<jsonBuffer.size()){
                while (cursor < jsonBuffer.size() && 
                    (jsonBuffer[cursor] == ' ' || jsonBuffer[cursor] == '\t' || 
                    jsonBuffer[cursor] == '\n' || jsonBuffer[cursor] == '\r')) {
                    cursor++;
                }
                if (cursor >= jsonBuffer.size()) break;
                if(jsonBuffer[cursor]=='n' && cursor<jsonBuffer.size()-4 && jsonBuffer.substr(cursor, 4)==u8"null"){
                    size_t idx1 = vertices.size();
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    EDGE_KIND edge_kind=parentStack.empty() ? EDGE_KIND_AST : getEdgeKind(current_key);
                    if(parentStack.back().is_array && edge_kind==EDGE_KIND_ENUM){
                        std::get<1>(vertices[parent_id]).append_enum_literal(jsonBuffer.substr(cursor, 4), false);
                    }
                    else if(schemaContext==MODE_DATAKEY || !is_schema_keyword(current_key))
                        vertices.emplace(idx1, jobject{.obj_type=JSON_NULL, .id=idx1, .parent_id=parentStack.back().vertex_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(cursor, 1), .depth=parentStack.size()});
                    if(vertices.size()>1 && edge_kind==EDGE_KIND_AST){
                        edges.emplace(std::get<1>(vertices.back()).parent_id, idx1, EDGE_KIND_AST, MODE_SCHEMA);
                    }
                    hitColon=false;
                    hitComma=false;
                    keyStart = 0;
                    keyEnd = 0;
                    cursor+=4;
                    continue;
                }
                else if(jsonBuffer[cursor]=='t' && cursor<jsonBuffer.size()-4 && jsonBuffer.substr(cursor, 4)==u8"true"){
                    size_t idx1 = vertices.size();
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    EDGE_KIND edge_kind=parentStack.empty() ? EDGE_KIND_AST : getEdgeKind(current_key);
                    if(edge_kind==EDGE_KIND_DEFAULT){

                    }
                    else if(parentStack.back().is_array && edge_kind==EDGE_KIND_ENUM){
                        std::get<1>(vertices[parent_id]).append_enum_literal(jsonBuffer.substr(cursor, 4), false);
                    }
                    else if(schemaContext==MODE_DATAKEY || !is_schema_keyword(current_key)){
                        vertices.emplace(idx1, jobject{.obj_type=JSON_BOOLEAN, .id=idx1, .parent_id=parent_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(cursor, 4), .depth=parentStack.size()});
                        if(vertices.size()>1){
                            edges.emplace(parent_id, idx1, EDGE_KIND_AST, MODE_SCHEMA);
                        }
                    }
                    hitColon=false;
                    hitComma=false;
                    keyStart = 0;
                    keyEnd = 0;
                    cursor+=4;
                    continue;
                }
                else if(jsonBuffer[cursor]=='f' && cursor<jsonBuffer.size()-5 && jsonBuffer.substr(cursor, 5)==u8"false"){
                    size_t idx1 = vertices.size();
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    EDGE_KIND edge_kind=parentStack.empty() ? EDGE_KIND_AST : getEdgeKind(current_key);
                    if(edge_kind==EDGE_KIND_ADDITIONAL_PROPERTIES){
                        std::get<1>(vertices[parent_id]).additional_properties=false;
                    }
                    else if(edge_kind==EDGE_KIND_ITEMS){
                        std::get<1>(vertices[parent_id]).additional_items=false;
                    }
                    else if(edge_kind==EDGE_KIND_ENUM){
                        std::get<1>(vertices[parent_id]).append_enum_literal(jsonBuffer.substr(cursor, 5), false);
                    }
                    else if(schemaContext==MODE_DATAKEY || !is_schema_keyword(current_key)){
                        vertices.emplace(idx1, jobject{.obj_type=JSON_BOOLEAN, .id=idx1, .parent_id=parent_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(cursor, 5), .depth=parentStack.size()});
                        if(vertices.size()>1){
                            edges.emplace(parent_id, idx1, parentStack.back().edge_kind, schemaContext);
                        }
                    }
                    // else if(edge_kind==EDGE_KIND_DEFINITIONS)ref_table.insert(std::get<1>(vertices[parentStack.back().vertex_id]).value, idx1);
                    hitColon=false;
                    hitComma=false;
                    keyStart = 0;
                    keyEnd = 0;
                    cursor+=5;
                    continue;
                }
                else if(jsonBuffer[cursor]=='{'){
                    size_t idx1 = vertices.size();
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    if(firstObject){
                        current_key=u8"root";
                    }
                    EDGE_KIND edge_kind=getEdgeKind(current_key);
                    if(parentStack.back().edge_kind==EDGE_KIND_PROPERTIES || parentStack.back().edge_kind==EDGE_KIND_PATTERN_PROPERTIES || parentStack.back().edge_kind==EDGE_KIND_REF || parentStack.back().edge_kind==EDGE_KIND_ITEMS || parentStack.back().edge_kind==EDGE_KIND_ADDITIONAL_PROPERTIES || parentStack.back().edge_kind==EDGE_KIND_PREFIX_ITEMS
                            || parentStack.back().edge_kind==EDGE_KIND_ONEOF || parentStack.back().edge_kind==EDGE_KIND_ANYOF|| parentStack.back().edge_kind==EDGE_KIND_ALLOF || parentStack.back().edge_kind==EDGE_KIND_IF || parentStack.back().edge_kind==EDGE_KIND_THEN || parentStack.back().edge_kind==EDGE_KIND_ELSE)
                        edge_kind=parentStack.back().edge_kind;
                    if (edge_kind == EDGE_KIND_AST) {
                        edge_kind = getEdgeKind(current_key);
                    }
                    // while(parentStack.back().edge_kind==EDGE_KIND_DEFINITIONS && parentStack.size()>1)parentStack.pop();
                    size_t parent_id=parentStack.back().vertex_id;
                    if (parentStack.back().edge_kind == EDGE_KIND_DEFINITIONS) {
                        parent_id = 0;          // Attach defintion rules directly to #0 (sibling of #1 root!)
                        //edge_kind = EDGE_KIND_AST;
                    }
                    SCHEMA_CONTEXT schemaContext=(edge_kind == EDGE_KIND_PATTERN_PROPERTIES) ? MODE_REGEXKEY : (edge_kind==EDGE_KIND_PROPERTIES || edge_kind==EDGE_KIND_DEPENDENT_REQUIRED) ? MODE_DATAKEY : MODE_SCHEMA;
                    const bool is_literal_key_mode = (schemaContext == MODE_DATAKEY || schemaContext == MODE_REGEXKEY);
                    const bool creates_vertex = is_schema_object(current_key) &&
                        (is_literal_key_mode ||
                        parentStack.back().edge_kind == EDGE_KIND_ITEMS ||
                        parentStack.back().edge_kind == EDGE_KIND_ADDITIONAL_PROPERTIES ||
                        parentStack.back().edge_kind == EDGE_KIND_PREFIX_ITEMS ||
                        parentStack.back().edge_kind == EDGE_KIND_ONEOF ||
                        parentStack.back().edge_kind == EDGE_KIND_ANYOF ||
                        parentStack.back().edge_kind == EDGE_KIND_ALLOF ||
                        parentStack.back().edge_kind == EDGE_KIND_IF ||
                        parentStack.back().edge_kind == EDGE_KIND_THEN ||
                        parentStack.back().edge_kind == EDGE_KIND_ELSE ||
                        parentStack.back().edge_kind == EDGE_KIND_DEPENDENT_REQUIRED ||
                        parentStack.back().edge_kind == EDGE_KIND_PROPERTY_NAMES ||
                        parentStack.back().edge_kind == EDGE_KIND_CONTAINS ||
                        parentStack.back().edge_kind == EDGE_KIND_NOT ||
                        !is_schema_keyword(current_key));
                    const bool in_literal_container = !parentStack.empty() &&
                            (parentStack.back().edge_kind == EDGE_KIND_PROPERTIES ||
                            parentStack.back().edge_kind == EDGE_KIND_PATTERN_PROPERTIES||
                            parentStack.back().edge_kind == EDGE_KIND_DEPENDENT_REQUIRED);

                    if(edge_kind==EDGE_KIND_DEFINITIONS){
                        parentStack.emplace(size_t{0}, parentStack.size(), EDGE_KIND_DEFINITIONS, MODE_SCHEMA, false, false);
                    }
                    // else if(edge_kind==EDGE_KIND_DEPENDENT_REQUIRED || edge_kind==EDGE_KIND_DEPENDENT_SCHEMAS){
                    //     parentStack.emplace(parentStack.back().vertex_id, parentStack.back().depth, edge_kind, schemaContext, false);
                    // }
                    else if (creates_vertex && (in_literal_container || !is_metadata_only_keyword(current_key))) {
                        vertices.emplace(idx1, jobject{.obj_type = JSON_OBJECT, .context = schemaContext, .id = idx1, .parent_id = parent_id, .key = current_key, .value = jsonBuffer.substr(cursor, 1), .depth = parentStack.size()});
                        if (idx1 > 0) {
                            edges.emplace(parent_id, idx1, edge_kind, schemaContext);
                            if (edge_kind == EDGE_KIND_DEFINITIONS || firstObject) {
                                ref_table.insert(current_key, idx1);
                                rule_symbol_names[idx1] = current_key;
                            }
                            if(edge_kind == EDGE_KIND_CONTAINS){
                                std::get<1>(vertices[parent_id]).has_contains = true;                                
                            }
                        }
                        parentStack.emplace(idx1, parentStack.size(), EDGE_KIND_AST, MODE_SCHEMA, true);
                    }
                    else {
                        parentStack.emplace(parentStack.back().vertex_id, parentStack.back().depth, edge_kind, schemaContext, false);
                    }
                    keyStart = 0;
                    keyEnd = 0;
                    hitColon=false;
                    hitComma=false;
                    firstObject=false;
                }
                else if (jsonBuffer[cursor] == '}') {
                    if (!parentStack.empty() && !pendingRequired.empty()) {
                        const size_t owner_id = parentStack.back().vertex_id;
                        while (!pendingRequired.empty() && pendingRequired.back().owner_vertex_id == owner_id) {
                            const auto req_key = pendingRequired.back().key;
                            pendingRequired.pop();

                            bool found = false;
                            for (size_t vid = 0; vid < vertices.size(); ++vid) {
                                if (std::get<1>(vertices[vid]).parent_id == owner_id &&
                                    std::get<1>(vertices[vid]).key == req_key) {
                                    std::get<1>(vertices[vid]).is_required = true;
                                    found = true;
                                }
                            }

                            // Stub property vertex for subschemas like `then: { "required": ["url"] }` that omit `properties`
                            if (!found && !req_key.empty()) {
                                size_t stub_id = vertices.size();
                                vertices.emplace(stub_id, jobject{
                                    .obj_type = JSON_OBJECT,
                                    .context = MODE_DATAKEY,
                                    .id = stub_id,
                                    .parent_id = owner_id,
                                    .key = req_key,
                                    .is_required = true
                                });
                                edges.emplace(owner_id, stub_id, EDGE_KIND_PROPERTIES, MODE_DATAKEY);
                            }
                        }
                    }

                    if (parentStack.size() > 1) parentStack.pop();
                }
                else if(jsonBuffer[cursor]=='['){
                   size_t idx1 = vertices.size();
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    if (parentStack.back().context != MODE_DATAKEY &&
                        parentStack.back().context != MODE_REGEXKEY &&
                        (current_key == u8"examples" || current_key == u8"default")) {
                        size_t depth = 1;
                        ++cursor;
                        while (cursor < jsonBuffer.size() && depth > 0) {
                            if (jsonBuffer[cursor] == '"') {
                                ++cursor;
                                while (cursor < jsonBuffer.size() && jsonBuffer[cursor] != '"') {
                                    if (jsonBuffer[cursor] == '\\') ++cursor;
                                    ++cursor;
                                }
                            } else if (jsonBuffer[cursor] == '[') {
                                ++depth;
                            } else if (jsonBuffer[cursor] == ']') {
                                --depth;
                            }
                            ++cursor;
                        }
                        --cursor; // Loop increment will advance past closing ']'
                        keyStart = 0;
                        keyEnd = 0;
                        hitColon = false;
                        continue;
                    }

                    EDGE_KIND edge_kind=getEdgeKind(current_key);
                    if(edge_kind==EDGE_KIND_DEFINITIONS && parentStack.size()>1)parentStack.pop();
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(false&&parentStack.back().edge_kind == EDGE_KIND_PATTERN_PROPERTIES) ? MODE_REGEXKEY : (std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    const bool is_literal_key_mode = (schemaContext == MODE_DATAKEY);// || schemaContext == MODE_REGEXKEY);
                    /*if(schemaContext==MODE_DATAKEY || edge_kind==EDGE_KIND_PROPERTIES || edge_kind==EDGE_KIND_REQUIRED || !is_schema_keyword(current_key)){
                        vertices.emplace(idx1, jobject{.obj_type=JSON_ARRAY, .id=idx1, .parent_id=parent_id, .key=current_key, .value=jsonBuffer.substr(cursor, 1), .depth=parentStack.size()});
                        if(vertices.size()>1){
                            edges.push(parent_id, idx1, parentStack.back().edge_kind, schemaContext);
                        }
                    }*/
                    // keyStart = 0;
                    // keyEnd = 0;
                    if(edge_kind == EDGE_KIND_DEPENDENT_REQUIRED){
                        std::get<1>(vertices.back()).key=current_key;
                        vertices.emplace(idx1, jobject{.obj_type=JSON_ARRAY, .id=idx1, .parent_id=parent_id, .key=current_key, .value=jsonBuffer.substr(cursor, 1), .depth=parentStack.size()});
                        if(vertices.size()>1){
                            edges.emplace(parent_id, idx1, parentStack.back().edge_kind, schemaContext);
                        }
                    }
                    /*else*/ if(is_literal_key_mode || edge_kind == EDGE_KIND_PREFIX_ITEMS || !is_schema_keyword(current_key))
                        parentStack.emplace(std::get<1>(vertices.back()).id, parentStack.size(), edge_kind, schemaContext, is_schema_object(current_key), true);
                    else if(edge_kind == EDGE_KIND_ALLOF || edge_kind == EDGE_KIND_IF || edge_kind == EDGE_KIND_THEN || edge_kind == EDGE_KIND_ELSE){
                        parentStack.emplace(parentStack.back().vertex_id, parentStack.back().depth, edge_kind, parentStack.back().context, parentStack.back().is_schema_object, true);
                        keyStart = 0;
                        keyEnd = 0;
                    }
                    else if(edge_kind == EDGE_KIND_REQUIRED || edge_kind==EDGE_KIND_TYPE)
                        parentStack.emplace(parentStack.back().vertex_id, parentStack.back().depth, edge_kind, parentStack.back().context, parentStack.back().is_schema_object, true);
                    else
                        parentStack.emplace(parentStack.back().vertex_id, parentStack.back().depth, parentStack.back().edge_kind, parentStack.back().context, parentStack.back().is_schema_object, true);
                    //else //parentStack.back().edge_kind=edge_kind;
                    // if(edge_kind==EDGE_KIND_TYPE){
                    //     //parentStack.back().edge_kind=edge_kind;
                    //     std::get<1>(vertices.back()).is_array=true;
                    // }
                    parentStack.back().is_array=true;
                    hitColon=false;
                    hitComma=false;
                }
                else if(jsonBuffer[cursor]==']'){
                    if(parentStack.size() > 1)parentStack.pop();
                }
                else if(jsonBuffer[cursor]=='"'){
                    cursor++;
                    size_t startOffset=cursor;
                    while(cursor<jsonBuffer.size()){
                        if (jsonBuffer[cursor] == u8'\\') {
                            cursor += 2; // Skip escaped character (\", \\, \n, etc.)
                            continue;
                        }
                        if (jsonBuffer[cursor] == u8'"') {
                            break;
                        }
                        cursor++;
                    };
                    if(std::get<1>(vertices[parentStack.back().vertex_id]).obj_type==JSON_ARRAY || parentStack.back().is_array){
                        size_t idx1 = vertices.size();
                        std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                        EDGE_KIND edge_kind=getEdgeKind(std::get<1>(vertices[parentStack.back().vertex_id]).key);
                        if(parentStack.back().edge_kind==EDGE_KIND_REQUIRED || parentStack.back().edge_kind==EDGE_KIND_TYPE || parentStack.back().edge_kind==EDGE_KIND_ENUM || parentStack.back().edge_kind==EDGE_KIND_DEPENDENT_REQUIRED)
                        edge_kind=parentStack.back().edge_kind;
                        size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                        SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                        // std::get<1>(vertices[parentStack[parentStack.size()-1].vertex_id]).is_required=true;
                        if(edge_kind==EDGE_KIND_REF){
                            if(jsonBuffer.substr(startOffset, cursor - startOffset).starts_with(u8"#/definitions/"))startOffset+=14;
                            else if(jsonBuffer.substr(startOffset, cursor - startOffset).starts_with(u8"#/$defs/"))startOffset+=8;
                        }
                        else if (edge_kind == EDGE_KIND_REQUIRED) {
                            pendingRequired.emplace(parentStack.back().vertex_id, jsonBuffer.substr(startOffset, cursor - startOffset));
                        }
                        else if(edge_kind==EDGE_KIND_FORMAT){
                            std::get<1>(vertices[parentStack.back().vertex_id]).format=jsonBuffer.substr(startOffset, cursor - startOffset);
                        }
                        else if(edge_kind==EDGE_KIND_TYPE){
                            std::get<1>(vertices[parentStack.back().vertex_id]).type_mask|=parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
                            if (current_key == u8"array") {
                                std::get<1>(vertices[parentStack.back().vertex_id]).is_array = true;
                            }
                        }
                        else if(edge_kind==EDGE_KIND_ENUM || EDGE_KIND_DEPENDENT_REQUIRED){
                            std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                        }
                        // else if(edge_kind==EDGE_KIND_ALLOF){
                        //     parentStack.back().is_array=true;
                        // }
                        // else if(schemaContext==MODE_DATAKEY || edge_kind==EDGE_KIND_TYPE || edge_kind==EDGE_KIND_ITEMS || parentStack.back().edge_kind==EDGE_KIND_PROPERTIES || parentStack.back().edge_kind==EDGE_KIND_PATTERN_PROPERTIES || parentStack.back().edge_kind==EDGE_KIND_REF || !is_schema_keyword(current_key)){
                        //     vertices.emplace(idx1, jobject{.obj_type=JSON_STRING, .id=idx1, .parent_id=parent_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(startOffset, cursor - startOffset), .depth=parentStack.size()});
                        //     edges.emplace(parent_id, idx1, edge_kind, schemaContext);
                        // }
                        // else parentStack.back().edge_kind=edge_kind;
                        keyStart = 0;
                        keyEnd = 0;
                    }
                    else if(!hitColon){
                        if(parentStack.size()>1 && parentStack[parentStack.size()-2].edge_kind == EDGE_KIND_DEPENDENT_REQUIRED){
                                std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                                std::get<1>(vertices.back()).key=jsonBuffer.substr(startOffset, cursor - startOffset);
                                std::get<1>(vertices.back()).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                        }
                        else if (!parentStack.empty() && (parentStack.back().is_array)) {
                            if(parentStack.back().edge_kind == EDGE_KIND_REQUIRED){
                                pendingRequired.emplace(
                                    parentStack.back().vertex_id,
                                    jsonBuffer.substr(startOffset, cursor - startOffset)
                                );
                            } else if (parentStack.back().edge_kind == EDGE_KIND_TYPE) {
                                std::get<1>(vertices[parentStack.back().vertex_id]).type_mask |= parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
                            } else if (parentStack.size()>1 && parentStack[parentStack.size()-1].edge_kind == EDGE_KIND_DEPENDENT_REQUIRED) {
                                std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                                std::get<1>(vertices[parentStack[parentStack.size()-1].vertex_id]).key=current_key;
                                std::get<1>(vertices[parentStack[parentStack.size()-1].vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                            } else if (parentStack.back().edge_kind == EDGE_KIND_ENUM) {
                                std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                            }
                            keyStart = 0;
                            keyEnd = 0;
                        } else {
                            keyStart=startOffset;
                            keyEnd=cursor;
                            std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                            size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                            SCHEMA_CONTEXT schemaContext=(current_key==u8"patternProperties") ? MODE_REGEXKEY : (!parentStack.empty() && current_key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                            const bool in_literal_container = !parentStack.empty() &&
                                    (parentStack.back().edge_kind == EDGE_KIND_PROPERTIES ||
                                    parentStack.back().edge_kind == EDGE_KIND_PATTERN_PROPERTIES);
                            const bool is_literal_key_mode = in_literal_container || (schemaContext == MODE_DATAKEY || schemaContext == MODE_REGEXKEY);
                            if(!in_literal_container && is_keyword_implemented(current_key)) {
                            }
                            EDGE_KIND edge_kind=getEdgeKind(current_key);
                            if(!is_literal_key_mode && edge_kind==EDGE_KIND_REQUIRED){
                                //parentStack.back().edge_kind=edge_kind;
                            }
                            else if (!is_literal_key_mode && edge_kind == EDGE_KIND_TYPE) {
                                // std::get<1>(vertices[parentStack.back().vertex_id]).type_mask |=
                                //     parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
                                    parentStack.back().edge_kind=edge_kind;
                                // keyStart = 0;
                                // keyEnd = 0;
                            }
                            else if(edge_kind==EDGE_KIND_DEFINITIONS){
                                while (!pendingRequired.empty() && pendingRequired.back().owner_vertex_id == parentStack.back().vertex_id) {
                                    pendingRequired.pop();
                                }
                                // while(parentStack.size()>1)parentStack.pop();
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if(!is_literal_key_mode && edge_kind==EDGE_KIND_ITEMS){
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if(!is_literal_key_mode && edge_kind==EDGE_KIND_NOT){
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if((edge_kind==EDGE_KIND_IF || edge_kind==EDGE_KIND_THEN || edge_kind==EDGE_KIND_ELSE)){
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if((edge_kind==EDGE_KIND_DEPENDENT_REQUIRED || edge_kind==EDGE_KIND_DEPENDENT_SCHEMAS)){
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if(is_literal_key_mode && (edge_kind==EDGE_KIND_PROPERTIES || edge_kind==EDGE_KIND_PATTERN_PROPERTIES)){
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if(!is_literal_key_mode && is_schema_keyword(current_key))
                                parentStack.back().edge_kind=edge_kind;
                        }
                    }
                    else{
                        size_t idx1 = vertices.size();
                        std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                        if(is_schema_keyword(current_key) && !is_keyword_implemented(current_key)) {
                        }
                        EDGE_KIND edge_kind=getEdgeKind(current_key);
                        size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                        SCHEMA_CONTEXT schemaContext=(current_key==u8"patternProperties") ? MODE_REGEXKEY : (!parentStack.empty() && (current_key==u8"properties" || current_key==u8"dependentRequired")) ? MODE_DATAKEY : MODE_SCHEMA;
                        const bool is_literal_key_mode = (schemaContext == MODE_DATAKEY || schemaContext == MODE_REGEXKEY);
                        if (edge_kind!=EDGE_KIND_PROPERTIES && (current_key == u8"$schema" || current_key == u8"$id" || current_key == u8"$comment" || current_key == u8"title" || current_key == u8"description"
                              || current_key == u8"tsType" || current_key == u8"examples" || current_key == u8"vocabulary" || current_key == u8"default" || current_key.starts_with(u8"x-"))) {
                            cursor++;
                            if (current_key == u8"examples" || current_key == u8"default" || current_key.starts_with(u8"x-")) {
                                // 1. Skip past the colon and any leading formatting whitespace
                                while (cursor < jsonBuffer.size() && 
                                    (jsonBuffer[cursor] == ':' || jsonBuffer[cursor] == ' ' || 
                                    jsonBuffer[cursor] == '\t' || jsonBuffer[cursor] == '\n' || jsonBuffer[cursor] == '\r')) {
                                    cursor++;
                                }

                                if (cursor >= jsonBuffer.size()) [[unlikely]] continue;

                                // 2. Identify if the value is a compound block or a raw primitive
                                const char head = static_cast<char>(jsonBuffer[cursor]);
                                
                                if (head == '[' || head == '{') {
                                    // --- CASE A: COMPOUND CONTAINERS (Your existing depth loop) ---
                                    size_t depth = 0;
                                    while (cursor < jsonBuffer.size()) {
                                        const char current = static_cast<char>(jsonBuffer[cursor]);
                                        
                                        if (current == '[' || current == '{') {
                                            depth++;
                                        } else if (current == ']' || current == '}') {
                                            depth--;
                                        }
                                        
                                        cursor++; // Move cursor forward
                                        
                                        if (depth == 0) {
                                            break; // Fully balanced container scope cleared!
                                        }
                                    }
                                } else {
                                    // --- CASE B: LOOSE PRIMITIVES (Numbers, Strings, Booleans, Nulls) ---
                                    bool in_string = (head == '"');
                                    if (in_string) {
                                        cursor++; // Step past the opening quote
                                    }

                                    while (cursor < jsonBuffer.size()) {
                                        const char current = static_cast<char>(jsonBuffer[cursor]);

                                        if (in_string) {
                                            // Catch string escape sequences so we don't accidentally trip on \"
                                            if (current == '\\' && cursor + 1 < jsonBuffer.size()) {
                                                cursor += 2;
                                                continue;
                                            }
                                            if (current == '"') {
                                                cursor++; // Consume the closing quote
                                                break;    // Pure string primitive successfully skipped!
                                            }
                                        } else {
                                            // For raw numbers, booleans, and nulls, any structural structural delimiter 
                                            // tells us the primitive value token stream has officially completed.
                                            if (current == ',' || current == '}' || current == ']' || 
                                                current == ' ' || current == '\t' || current == '\n' || current == '\r') {
                                                // NOTE: Do NOT consume the structural token itself! 
                                                // Let your parent parsing frame process the comma or brace.
                                                break; 
                                            }
                                        }
                                        cursor++;
                                    }
                                }
                                // gbnfAcc.append(" ");
                                // gbnfAcc.append_int(cursor);
                                // gbnfAcc.append("\n");
                                continue; // Safely jump directly to your next valid schema property key!
                            }
                            continue;
                        }
                        if(current_key == u8"$anchor"){
                            std::get<1>(vertices[parentStack.back().vertex_id]).anchor = jsonBuffer.substr(startOffset, cursor - startOffset);
                        }
                        if (edge_kind == EDGE_KIND_REF) {
                            auto ref_sv = jsonBuffer.substr(startOffset, cursor - startOffset);
                            if (ref_sv.starts_with(u8"#/definitions/")) {
                                std::get<1>(vertices[parentStack.back().vertex_id]).value = ref_sv.substr(14);
                            } else if (ref_sv.starts_with(u8"#/$defs/")) {
                                std::get<1>(vertices[parentStack.back().vertex_id]).value = ref_sv.substr(8);
                            } else if (ref_sv == u8"#") {
                                std::get<1>(vertices[parentStack.back().vertex_id]).value = u8"root";
                            } else if (ref_sv.starts_with(u8"#")) {
                                // Anchor ref (e.g. "#nodeAnchor") -> resolve to matching vertex's rule name (`key`)
                                std::u8string_view target_anchor = ref_sv.substr(1);
                                std::u8string_view resolved = u8"value";
                                for (size_t v = 1; v < vertices.size(); ++v) {
                                    const auto& cand = std::get<1>(vertices[v]);
                                    if (cand.anchor == target_anchor && !cand.key.empty()) {
                                        resolved = cand.key;
                                        break;
                                    }
                                }
                                std::get<1>(vertices[parentStack.back().vertex_id]).value = resolved;
                            } else {
                                // External schema URI -> generic JSON `value`
                                std::get<1>(vertices[parentStack.back().vertex_id]).value = u8"value";
                            }
                            std::get<1>(vertices[parentStack.back().vertex_id]).is_ref = true;
                            parentStack.back().edge_kind = edge_kind;
                        }
                        else if(edge_kind==EDGE_KIND_REQUIRED){
                            size_t owner_id = parentStack.back().vertex_id;
                            pendingRequired.emplace(owner_id, jsonBuffer.substr(startOffset, cursor - startOffset));
                        }
                        else if(edge_kind==EDGE_KIND_ITEMS){
                            parentStack.back().edge_kind=edge_kind;
                            std::get<1>(vertices[parentStack.back().vertex_id]).value=jsonBuffer.substr(startOffset, cursor - startOffset);
                        }
                        else if(edge_kind==EDGE_KIND_TYPE){
                            parentStack.back().edge_kind=edge_kind;
                            std::get<1>(vertices[parentStack.back().vertex_id]).type_mask|=parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
                        }
                        else if(edge_kind==EDGE_KIND_FORMAT){
                            parentStack.back().edge_kind=edge_kind;
                            std::get<1>(vertices[parentStack.back().vertex_id]).format=jsonBuffer.substr(startOffset, cursor - startOffset);
                        }
                        else if (edge_kind == EDGE_KIND_PATTERN) {
                            auto& target_obj = std::get<1>(vertices[parentStack.back().vertex_id]);
                            parentStack.back().edge_kind = edge_kind;
                            target_obj.pattern = jsonBuffer.substr(startOffset, cursor - startOffset);
                            target_obj.type_mask |= SCHEMA_TYPE_STRING;
                        }
                        else if (edge_kind == EDGE_KIND_CONST) {
                            parentStack.back().edge_kind=edge_kind;
                            std::get<1>(vertices[parentStack.back().vertex_id]).const_value = jsonBuffer.substr(startOffset, cursor - startOffset);
                        }
                        else if (edge_kind == EDGE_KIND_ENUM) {
                            parentStack.back().edge_kind=edge_kind;
                            std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                        }
                        // else if ( std::get<2>(edges.back()) == EDGE_KIND_DEPENDENT_REQUIRED) {
                        //     std::get<1>(vertices[parentStack.back().vertex_id]).key=current_key;
                        //     std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                        //     std::get<3>(edges.back())=MODE_DATAKEY;
                        // }
                        else if(is_literal_key_mode || edge_kind==EDGE_KIND_PROPERTIES || edge_kind==EDGE_KIND_PATTERN_PROPERTIES || edge_kind==EDGE_KIND_REF || edge_kind==EDGE_KIND_TYPE || !is_schema_keyword(current_key)){
                            vertices.emplace(idx1, jobject{.obj_type=JSON_STRING, .context=schemaContext, .id=idx1, .parent_id=parent_id, .key=current_key, .value=jsonBuffer.substr(startOffset, cursor - startOffset), .depth=parentStack.size()});
                            edges.emplace(parent_id, idx1, edge_kind, schemaContext);
                            if(edge_kind==EDGE_KIND_REF){
                                std::get<1>(vertices.back()).is_ref=true;
                            }
                        }
                        // else parentStack.back().edge_kind=edge_kind;
                        parentStack.back().edge_kind = EDGE_KIND_AST;
                        hitColon=false;
                        hitComma=false;
                        keyStart = 0;
                        keyEnd = 0;
                    }
                    //cursor++;
                    
                }
                else if(jsonBuffer[cursor]=='-' || jsonBuffer[cursor]=='.' || (jsonBuffer[cursor]>='0' && jsonBuffer[cursor]<='9')){
                    size_t itStart=cursor;
                    cursor++;
                    bool hitPeriod=(jsonBuffer[cursor]=='.') ? true : false;
                    size_t c=0;
                    while((jsonBuffer[cursor]>='0' && jsonBuffer[cursor]<='9') || jsonBuffer[cursor]=='.'){if(!hitPeriod && jsonBuffer[cursor]=='.')hitPeriod=true;cursor++;c++;};
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    EDGE_KIND edge_kind=parentStack.empty() ? EDGE_KIND_AST : getEdgeKind(current_key);
                    if(parentStack.back().is_array && edge_kind==EDGE_KIND_ENUM){
                        std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(keyStart, keyEnd - keyStart), false);
                    }
                    if (edge_kind==EDGE_KIND_MINIMUM) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).minimum = parsed_number(jsonBuffer.substr(itStart, cursor - itStart));
                    } else if (edge_kind==EDGE_KIND_MAXIMUM) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).maximum = parsed_number(jsonBuffer.substr(itStart, cursor - itStart));
                    } else if (edge_kind==EDGE_KIND_EXCLUSIVE_MINIMUM) {
                        auto& target = std::get<1>(vertices[parentStack.back().vertex_id]);
                        target.minimum = parsed_number(jsonBuffer.substr(itStart, cursor - itStart));
                        target.exclusive_min = true;
                    } else if (edge_kind==EDGE_KIND_EXCLUSIVE_MAXIMUM) {
                        auto& target = std::get<1>(vertices[parentStack.back().vertex_id]);
                        target.maximum = parsed_number(jsonBuffer.substr(itStart, cursor - itStart));
                        target.exclusive_max = true;
                    }
                    else if (edge_kind==EDGE_KIND_MIN_LENGTH) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).min_length = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    } else if (edge_kind==EDGE_KIND_MAX_LENGTH) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).max_length = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    }
                    else if (edge_kind==EDGE_KIND_MIN_ITEMS) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).min_items = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    }
                    else if (edge_kind==EDGE_KIND_MAX_ITEMS) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).max_items = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    }
                    else if (edge_kind==EDGE_KIND_MIN_PROPERTIES) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).min_properties = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    } else if (edge_kind==EDGE_KIND_MAX_PROPERTIES) {
                        std::get<1>(vertices[parentStack.back().vertex_id]).max_properties = parsed_uint(jsonBuffer.substr(itStart, cursor - itStart));
                    }
                    else if(hitPeriod){
                        size_t idx1 = vertices.size();
                        vertices.emplace(idx1, jobject{.obj_type=JSON_NUMBER, .id=idx1, .parent_id=parentStack.back().vertex_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(itStart, cursor - itStart), .depth=parentStack.size()});
                        edges.emplace(std::get<1>(vertices.back()).parent_id, idx1, edge_kind, MODE_SCHEMA);
                    }
                    else{
                        size_t idx1 = vertices.size();
                        vertices.emplace(idx1, jobject{.obj_type=JSON_NUMBER, .id=idx1, .parent_id=parentStack.back().vertex_id, .key=jsonBuffer.substr(keyStart, keyEnd - keyStart), .value=jsonBuffer.substr(itStart, cursor - itStart), .depth=parentStack.size()});
                        edges.emplace(std::get<1>(vertices.back()).parent_id, idx1, edge_kind, MODE_SCHEMA);
                    }
                    hitColon=false;
                    hitComma=false;
                    keyStart = 0;
                    keyEnd = 0;
                    
                }
                else if(jsonBuffer[cursor]==':'){
                    hitColon=true;
                    hitComma=false;
                }
                else if(jsonBuffer[cursor]==','){
                    hitComma=true;
                    hitColon=false;
                    keyStart = 0;
                    keyEnd = 0;
                }
                else if(jsonBuffer[cursor]=='\\'){
                    cursor++;
                }
                cursor++;
            }

// Count optional vs required EDGE_KIND_PROPERTIES children per vertex
std::array<size_t, MaxNodes> opt_prop_counts{};
std::array<bool, MaxNodes> has_req_props{};
const size_t base_edge_count = edges.size();
for (size_t e = 0; e < base_edge_count; ++e) {
    if (std::get<2>(edges[e]) == EDGE_KIND_PROPERTIES) {
        size_t src = std::get<0>(edges[e]);
        size_t dst = std::get<1>(edges[e]);
        if (std::get<1>(vertices[dst]).is_required) {
            has_req_props[src] = true;
        } else {
            opt_prop_counts[src]++;
        }
    }
}

// Flatten EDGE_KIND_ALLOF branches (inline objects and $ref definitions) into the owning object
const size_t pre_allof_edges = edges.size();
for (size_t e = 0; e < pre_allof_edges; ++e) {
    if (std::get<2>(edges[e]) != EDGE_KIND_ALLOF) continue;

    const size_t owner_id = std::get<0>(edges[e]);
    const size_t branch_id = std::get<1>(edges[e]);
    const auto& branch_obj = std::get<1>(vertices[branch_id]);

    // Resolve source vertex: either the $ref definition target or the inline branch vertex itself
    size_t source_id = branch_id;
    if (branch_obj.is_ref && !branch_obj.value.empty()) {
        for (size_t v = 1; v < vertices.size(); ++v) {
            const auto& cand = std::get<1>(vertices[v]);
            if (cand.parent_id == 0 && cand.key == branch_obj.value) {
                source_id = v;
                break;
            }
        }
    }

    auto& owner_obj = std::get<1>(vertices[owner_id]);
    const auto& src_obj = std::get<1>(vertices[source_id]);
    owner_obj.type_mask = static_cast<SCHEMA_TYPE>(
        static_cast<uint8_t>(owner_obj.type_mask) | static_cast<uint8_t>(src_obj.type_mask)
    );
    if (!src_obj.additional_properties) {
        owner_obj.additional_properties = false;
    }

    // Copy outgoing property / patternProperty / additionalProperties edges from source_id to owner_id
    for (size_t sub = 0; sub < pre_allof_edges; ++sub) {
        if (std::get<0>(edges[sub]) == source_id) {
            EDGE_KIND sub_kind = std::get<2>(edges[sub]);
            if (sub_kind == EDGE_KIND_PROPERTIES ||
                sub_kind == EDGE_KIND_PATTERN_PROPERTIES ||
                sub_kind == EDGE_KIND_ADDITIONAL_PROPERTIES) {
                edges.emplace(owner_id, std::get<1>(edges[sub]), sub_kind, std::get<3>(edges[sub]));
            }
        }
    }
}

// Lower EDGE_KIND_DEPENDENT_REQUIRED into a two-branch EDGE_KIND_ONEOF pair
const size_t pre_dep_edges = edges.size();
const size_t pre_dep_verts = vertices.size();
for (size_t owner_id = 1; owner_id < pre_dep_verts; ++owner_id) {
    size_t dep_id = 0;
    for (size_t e = 0; e < pre_dep_edges; ++e) {
        if (std::get<0>(edges[e]) == owner_id &&
            std::get<2>(edges[e]) == EDGE_KIND_DEPENDENT_REQUIRED) {
            dep_id = std::get<1>(edges[e]);
            break;
        }
    }
    if (dep_id == 0) continue;

    const auto& dep_obj = std::get<1>(vertices[dep_id]);
    const std::u8string_view trigger_key = dep_obj.key;

    auto clone_prop_onto = [&](size_t target_obj_id, size_t src_prop_id) -> size_t {
        size_t new_prop_id = vertices.size();
        jobject copy_obj = std::get<1>(vertices[src_prop_id]);
        copy_obj.id = new_prop_id;
        copy_obj.parent_id = target_obj_id;
        vertices.emplace(new_prop_id, copy_obj);
        edges.emplace(target_obj_id, new_prop_id, EDGE_KIND_PROPERTIES, MODE_DATAKEY);

        for (size_t sub = 0; sub < pre_dep_edges; ++sub) {
            if (std::get<0>(edges[sub]) == src_prop_id) {
                edges.emplace(new_prop_id, std::get<1>(edges[sub]), std::get<2>(edges[sub]), std::get<3>(edges[sub]));
            }
        }
        return new_prop_id;
    };

    // Branch 1: `trigger_key` IS present -> both `trigger_key` and all `dep_obj.enum_values` become required
    size_t with_dep_id = vertices.size();
    {
        jobject v_obj = std::get<1>(vertices[owner_id]);
        v_obj.id = with_dep_id;
        v_obj.parent_id = owner_id;
        v_obj.key = u8"";
        v_obj.type_mask = SCHEMA_TYPE_OBJECT;
        vertices.emplace(with_dep_id, v_obj);
        edges.emplace(owner_id, with_dep_id, EDGE_KIND_ONEOF, MODE_SCHEMA);

        for (size_t e = 0; e < pre_dep_edges; ++e) {
            if (std::get<0>(edges[e]) == owner_id && std::get<2>(edges[e]) == EDGE_KIND_PROPERTIES) {
                size_t cloned_id = clone_prop_onto(with_dep_id, std::get<1>(edges[e]));
                auto& cloned_prop = std::get<1>(vertices[cloned_id]);
                if (cloned_prop.key == trigger_key) {
                    cloned_prop.is_required = true;
                }
                for (size_t k = 0; k < dep_obj.enum_values.size(); ++k) {
                    if (cloned_prop.key == dep_obj.enum_values[k].text) {
                        cloned_prop.is_required = true;
                    }
                }
            }
        }
    }

    // Branch 2: `trigger_key` is ABSENT -> omit `trigger_key` from properties
    size_t without_dep_id = vertices.size();
    {
        jobject v_obj = std::get<1>(vertices[owner_id]);
        v_obj.id = without_dep_id;
        v_obj.parent_id = owner_id;
        v_obj.key = u8"";
        v_obj.type_mask = SCHEMA_TYPE_OBJECT;
        vertices.emplace(without_dep_id, v_obj);
        edges.emplace(owner_id, without_dep_id, EDGE_KIND_ONEOF, MODE_SCHEMA);

        for (size_t e = 0; e < pre_dep_edges; ++e) {
            if (std::get<0>(edges[e]) == owner_id && std::get<2>(edges[e]) == EDGE_KIND_PROPERTIES) {
                size_t src_prop_id = std::get<1>(edges[e]);
                if (std::get<1>(vertices[src_prop_id]).key != trigger_key) {
                    clone_prop_onto(without_dep_id, src_prop_id);
                }
            }
        }
    }

    // Convert `owner_id` into a pure combinator container so `on_enter` emits `( branch1 | branch2 )`
    std::get<1>(vertices[owner_id]).type_mask = SCHEMA_TYPE_ANY;
}

// Lower EDGE_KIND_IF / EDGE_KIND_THEN / EDGE_KIND_ELSE into a two-branch EDGE_KIND_ONEOF pair
const size_t pre_ite_edges = edges.size();
const size_t pre_ite_verts = vertices.size();
for (size_t owner_id = 1; owner_id < pre_ite_verts; ++owner_id) {
    size_t if_id = 0;
    size_t then_id = 0;
    size_t else_id = 0;

    for (size_t e = 0; e < pre_ite_edges; ++e) {
        if (std::get<0>(edges[e]) != owner_id) continue;
        EDGE_KIND ek = std::get<2>(edges[e]);
        if (ek == EDGE_KIND_IF)   if_id   = std::get<1>(edges[e]);
        if (ek == EDGE_KIND_THEN) then_id = std::get<1>(edges[e]);
        if (ek == EDGE_KIND_ELSE) else_id = std::get<1>(edges[e]);
    }
    if (if_id == 0 || (then_id == 0 && else_id == 0)) continue;

    // Helper to clone a property vertex (and forward its child edges) onto a variant object
    auto clone_prop_onto = [&](size_t target_obj_id, size_t src_prop_id) -> size_t {
        size_t new_prop_id = vertices.size();
        jobject copy_obj = std::get<1>(vertices[src_prop_id]);
        copy_obj.id = new_prop_id;
        copy_obj.parent_id = target_obj_id;
        vertices.emplace(new_prop_id, copy_obj);
        edges.emplace(target_obj_id, new_prop_id, EDGE_KIND_PROPERTIES, MODE_DATAKEY);

        for (size_t sub = 0; sub < pre_ite_edges; ++sub) {
            if (std::get<0>(edges[sub]) == src_prop_id) {
                edges.emplace(new_prop_id, std::get<1>(edges[sub]), std::get<2>(edges[sub]), std::get<3>(edges[sub]));
            }
        }
        return new_prop_id;
    };

    // Helper to build one variant object by merging base owner_id + optional subschema overlays
    auto build_variant = [&](size_t overlay_a, size_t overlay_b) -> size_t {
        size_t var_id = vertices.size();
        jobject var_obj = std::get<1>(vertices[owner_id]);
        var_obj.id = var_id;
        var_obj.parent_id = owner_id;
        var_obj.key = u8"";
        var_obj.type_mask = SCHEMA_TYPE_OBJECT;
        vertices.emplace(var_id, var_obj);
        edges.emplace(owner_id, var_id, EDGE_KIND_ONEOF, MODE_SCHEMA);

        // 1. Copy base properties from owner_id
        for (size_t e = 0; e < pre_ite_edges; ++e) {
            if (std::get<0>(edges[e]) == owner_id && std::get<2>(edges[e]) == EDGE_KIND_PROPERTIES) {
                clone_prop_onto(var_id, std::get<1>(edges[e]));
            }
        }

        // 2. Apply overlay subschemas (`if` + `then`, or `else`)
        for (size_t ov : {overlay_a, overlay_b}) {
            if (ov == 0) continue;
            const auto& ov_obj = std::get<1>(vertices[ov]);
            if (!ov_obj.additional_properties) {
                std::get<1>(vertices[var_id]).additional_properties = false;
            }

            // Apply property-level overrides (const, enum, is_required, or new properties)
            for (size_t e = 0; e < pre_ite_edges; ++e) {
                if (std::get<0>(edges[e]) != ov || std::get<2>(edges[e]) != EDGE_KIND_PROPERTIES) continue;
                size_t ov_prop_id = std::get<1>(edges[e]);
                const auto& ov_prop = std::get<1>(vertices[ov_prop_id]);

                size_t matched_id = 0;
                for (size_t ve = 0; ve < edges.size(); ++ve) {
                    if (std::get<0>(edges[ve]) == var_id && std::get<2>(edges[ve]) == EDGE_KIND_PROPERTIES) {
                        size_t cand_id = std::get<1>(edges[ve]);
                        if (std::get<1>(vertices[cand_id]).key == ov_prop.key) {
                            matched_id = cand_id;
                            break;
                        }
                    }
                }
                if (matched_id == 0) {
                    matched_id = clone_prop_onto(var_id, ov_prop_id);
                }
                auto& dst_prop = std::get<1>(vertices[matched_id]);
                if (ov_prop.is_required) dst_prop.is_required = true;
                if (!ov_prop.const_value.empty()) {
                    dst_prop.const_value = ov_prop.const_value;
                    dst_prop.enum_values.clear();
                }
            }
        }
        return var_id;
    };

    size_t then_var = build_variant(if_id, then_id); // Branch 1: `if` + `then`
    size_t else_var = build_variant(else_id, 0);     // Branch 2: `else` (negates `if` consts)

    // Exclude `if`'s `const_value` from `else_var`'s enum choices so `else` only matches when `if` is false
    for (size_t e = 0; e < pre_ite_edges; ++e) {
        if (std::get<0>(edges[e]) != if_id || std::get<2>(edges[e]) != EDGE_KIND_PROPERTIES) continue;
        const auto& if_prop = std::get<1>(vertices[std::get<1>(edges[e])]);
        if (if_prop.const_value.empty()) continue;

        for (size_t ve = 0; ve < edges.size(); ++ve) {
            if (std::get<0>(edges[ve]) != else_var || std::get<2>(edges[ve]) != EDGE_KIND_PROPERTIES) continue;
            auto& else_prop = std::get<1>(vertices[std::get<1>(edges[ve])]);
            if (else_prop.key == if_prop.key && !else_prop.enum_values.empty()) {
                cairns::fixed_stack<enum_literal, 32> filtered{};
                for (size_t k = 0; k < else_prop.enum_values.size(); ++k) {
                    if (else_prop.enum_values[k].text != if_prop.const_value) {
                        filtered.emplace(else_prop.enum_values[k]);
                    }
                }
                else_prop.enum_values = std::move(filtered);
            }
        }
    }

    // Convert owner_id into a pure combinator container so `on_enter` emits `( branch1 | branch2 )`
    std::get<1>(vertices[owner_id]).type_mask = SCHEMA_TYPE_ANY;
}

// Materialize GBNF_PROPERTY_SLICE under #0 for objects with > 8 all-optional properties
for (size_t e = 0; e < base_edge_count; ++e) {
    if (std::get<2>(edges[e]) == EDGE_KIND_PROPERTIES) {
        size_t src = std::get<0>(edges[e]);
        size_t dst = std::get<1>(edges[e]);
        if (!has_req_props[src] && opt_prop_counts[src] > 8 && !std::get<1>(vertices[dst]).is_required) {
            size_t synth_id = vertices.size();
            const auto& prop_obj = std::get<1>(vertices[dst]);

            vertices.emplace(synth_id, jobject{
                .obj_type = GBNF_PROPERTY_SLICE,
                .context = MODE_DATAKEY,
                .id = synth_id,
                .parent_id = 0,
                .key = prop_obj.key,
                .value = prop_obj.value,
                .is_ref = prop_obj.is_ref,
                .additional_properties = prop_obj.additional_properties,
                .additional_items = prop_obj.additional_items,
                .type_mask = prop_obj.type_mask,
                .pattern = prop_obj.pattern,
                .format = prop_obj.format,
                .const_value = prop_obj.const_value,
                .enum_values = prop_obj.enum_values,
                .rule_id = dst,
                .is_array = prop_obj.is_array,
                .is_sliced = prop_obj.is_sliced,
                .enum_count = prop_obj.enum_count
            });
            edges.emplace(0, synth_id, EDGE_KIND_DEFINITIONS, MODE_SCHEMA);

            std::get<1>(vertices[dst]).is_sliced = true;
            // Forward outgoing edges of `dst` (e.g. `workspaces` -> `items`, `scripts` -> `additionalProperties`)
            for (size_t sub = 0; sub < base_edge_count; ++sub) {
                if (std::get<0>(edges[sub]) == dst) {
                    edges.emplace(synth_id, std::get<1>(edges[sub]), std::get<2>(edges[sub]), std::get<3>(edges[sub]));
                }
            }
        }
    }
}

    const size_t initial_edge_count = edges.size();
    for (size_t e = 0; e < initial_edge_count; ++e) {
        const auto& re = edges[e];
        if (std::get<2>(re) == EDGE_KIND_PATTERN_PROPERTIES) {
            size_t synth_id = vertices.size();
            const auto& target_obj = std::get<1>(vertices[std::get<1>(re)]);

            vertices.emplace(synth_id, jobject{
                .obj_type = GBNF_PATTERN_KEY,
                .context = MODE_REGEXKEY,
                .id = synth_id,
                .parent_id = 0,
                .key = target_obj.key,
                .value = target_obj.value,
                .is_ref = target_obj.is_ref,
                .type_mask = target_obj.type_mask,
                .pattern = target_obj.pattern,
                .format = target_obj.format,
                .const_value = target_obj.const_value,
                .enum_values = target_obj.enum_values,
                .rule_id = std::get<1>(re)
            });
            edges.emplace(0, synth_id, EDGE_KIND_DEFINITIONS, MODE_SCHEMA);

            for (size_t sub = 0; sub < initial_edge_count; ++sub) {
                if (std::get<0>(edges[sub]) == std::get<1>(re)) {
                    edges.emplace(synth_id, std::get<1>(edges[sub]), std::get<2>(edges[sub]), std::get<3>(edges[sub]));
                }
            }
        }
        if (std::get<2>(re) == EDGE_KIND_ITEMS) {
            const auto& target_obj = std::get<1>(vertices[std::get<1>(re)]);
            if (has_type(target_obj.type_mask, SCHEMA_TYPE_OBJECT)) {
                size_t synth_id = vertices.size();
                vertices.emplace(synth_id, jobject{
                    .obj_type = GBNF_ITEM_BLOCK,
                    .context = MODE_SCHEMA,
                    .id = synth_id,
                    .parent_id = 0,
                    .key = target_obj.key,
                    .value = target_obj.value,
                    .additional_properties = target_obj.additional_properties,
                    .type_mask = target_obj.type_mask,
                    .rule_id = std::get<1>(re)
                });
                edges.emplace(0, synth_id, EDGE_KIND_DEFINITIONS, MODE_SCHEMA);

                // Forward outgoing edges of `re.destination` (e.g. its properties) to `synth_id`
                const size_t current_edge_count = edges.size();
                for (size_t sub = 0; sub < current_edge_count; ++sub) {
                    if (std::get<0>(edges[sub]) == std::get<1>(re)) {
                        edges.emplace(synth_id, std::get<1>(edges[sub]), std::get<2>(edges[sub]), std::get<3>(edges[sub]));
                    }
                }
            }
        }

    }

            // Constexpr in-place stable partition: move required EDGE_KIND_PROPERTIES edges to the front
            size_t insert_pos = 0;
            for (size_t i = 0; i < edges.size(); ++i) {
                const bool is_req_prop =
                    (std::get<2>(edges[i]) == EDGE_KIND_PROPERTIES) &&
                    std::get<1>(vertices[std::get<1>(edges[i])]).is_required;
                if (is_req_prop) {
                    if (i != insert_pos) {
                        auto req_edge = edges[i];
                        for (size_t k = i; k > insert_pos; --k) {
                            edges[k] = edges[k - 1];
                        }
                        edges[insert_pos] = req_edge;
                    }
                    ++insert_pos;
                }
            }
            if(debug){
                cairns::graph_printer<AccumulatorSize> printer{};
                cairns::dfs(vertices, edges, printer, 0);
                printer.out+="\n";
                printer.out+="# number of vertices: ";
                printer.out.append_uint(vertices.size());
                printer.out+=", number of edges: ";
                printer.out.append_uint(edges.size());
                printer.out+="\n";
                for (size_t i = 0; i < edges.size(); ++i) {
                    printer.out+="# ";
                    printer.out.append_uint(std::get<0>(edges[i]));
                    printer.out+=" ";
                    printer.out.append_uint(std::get<1>(edges[i]));
                    printer.out+=" ";
                    printer.out.append_uint(std::get<2>(edges[i]));
                    printer.out+=" ";
                    printer.out.append_uint(std::get<3>(edges[i]));
                    printer.out+="\n";
                }
                return printer.out;
            }
            else{
                gbnf_emitter<AccumulatorSize> emitter{.vertices = std::span{vertices.data(), vertices.size()}};
                emitter.out += "# --- METAPHRASED LLAMA COMPATIBLE GBNF GRAMMAR ---\n";
                emitter.out += "# Generated automatically from source JSON Schema definitions\n\n";
                cairns::dfs(vertices, edges, emitter, 0);
                if (emitter.tail_features.needs_email) {
                        emitter.out += R"(format-email ::= "\"" [a-zA-Z0-9._%+-]+ "@" [a-zA-Z0-9-]+ ( "." [a-zA-Z0-9-]+ )* "." [a-zA-Z] [a-zA-Z]+ "\""
)";
                }
                if (emitter.tail_features.needs_uri) {
                    emitter.out += R"(format-uri ::= "\"" "https://" [a-zA-Z0-9./?=&_-]+ "\""
)";
                }
                if (emitter.tail_features.needs_date_time) {
                    emitter.out += R"(format-date-time ::= "\"" [0-9]{4} "-" [0-9]{2} "-" [0-9]{2} "T" [0-9]{2} ":" [0-9]{2} ":" [0-9]{2} "Z" "\""
)";
                }
                emitter.out += R"(
# --- Fundamental JSON Primitive & Structural Types ---
ws ::= [ \t\n\r]*
string ::= "\"" [^"\\]* "\""
number ::= [0-9]+ ("." [0-9]+)?
integer ::= [0-9]+
boolean ::= "true" | "false"
null ::= "null"

# --- Generic JSON Schema Structural Fallbacks ---
value  ::= object | array | string | number | boolean | null
object ::= "{" ws ( string ws ":" ws value ( ws "," ws string ws ":" ws value )* ws )? "}"
array  ::= "[" ws ( value ( ws "," ws value )* ws )? "]"
)";
                return emitter.out;                
            }
        }

    private:

        template <size_t MaxDepth>
        constexpr object_scope_frame& current_schema_frame(cairns::fixed_stack<object_scope_frame, MaxDepth>& stack) noexcept {
            for (size_t i = stack.size(); i > 0; --i) {
                if (stack[i - 1].context == MODE_SCHEMA) {
                    return stack[i - 1];
                }
            }
            return stack[0];
        }

        constexpr SCHEMA_TYPE parse_schema_type_token(std::u8string_view tok) noexcept {
            if (tok == u8"null")    return SCHEMA_TYPE_NULL;
            if (tok == u8"boolean") return SCHEMA_TYPE_BOOLEAN;
            if (tok == u8"object")  return SCHEMA_TYPE_OBJECT;
            if (tok == u8"array")   return SCHEMA_TYPE_ARRAY;
            if (tok == u8"number")  return SCHEMA_TYPE_NUMBER;
            if (tok == u8"string")  return SCHEMA_TYPE_STRING;
            if (tok == u8"integer") return SCHEMA_TYPE_INTEGER;
            return SCHEMA_TYPE_ANY;
        };

        // A simple constexpr flag helper to identify JSON Schema keywords
        constexpr bool is_schema_keyword(std::u8string_view key) {
            return key == u8"$schema" || key == u8"$id" || key == u8"$ref" || key == u8"$anchor" ||
                   key == u8"$dynamicAnchor" || key == u8"$dynamicRef" || key == u8"$vocabulary" ||
                   key == u8"$comment" || key == u8"$defs" || key == u8"definitions" ||
                   key == u8"title" || key == u8"description" || key == u8"default" ||
                   key == u8"deprecated" || key == u8"readOnly" || key == u8"writeOnly" ||
                   key == u8"examples" || key == u8"type" || key == u8"enum" || key == u8"const" ||
                   key == u8"multipleOf" || key == u8"maximum" || key == u8"exclusiveMaximum" ||
                   key == u8"minimum" || key == u8"exclusiveMinimum" ||
                   key == u8"maxLength" || key == u8"minLength" || key == u8"pattern" || key == u8"format" ||
                   key == u8"contentMediaType" || key == u8"contentEncoding" || key == u8"contentSchema" ||
                   key == u8"items" || key == u8"prefixItems" || key == u8"additionalItems" ||
                   key == u8"unevaluatedItems" || key == u8"contains" || key == u8"minContains" ||
                   key == u8"maxContains" || key == u8"maxItems" || key == u8"minItems" ||
                   key == u8"uniqueItems" || key == u8"properties" || key == u8"patternProperties" ||
                   key == u8"additionalProperties" || key == u8"unevaluatedProperties" ||
                   key == u8"required" || key == u8"propertyNames" || key == u8"minProperties" ||
                   key == u8"maxProperties" || key == u8"dependentRequired" ||
                   key == u8"dependentSchemas" || key == u8"dependencies" ||
                   key == u8"allOf" || key == u8"anyOf" || key == u8"oneOf" || key == u8"not" ||
                   key == u8"if" || key == u8"then" || key == u8"else";
        };

        constexpr bool is_keyword_implemented(std::u8string_view key) {
            if(key == u8"$schema") return true;
            if(key == u8"$id") return true;
            if(key == u8"$ref") return true;
            if(key == u8"$anchor") return true;
            if(key == u8"$dynamicAnchor") throw "JSON Schema keyword not implemented: $dynamicAnchor";
            if(key == u8"$dynamicRef") throw "JSON Schema keyword not implemented: $dynamicRef";
            if(key == u8"$vocabulary") return true;
            if(key == u8"$comment") return true;
            if(key == u8"$defs") return true;
            if(key == u8"definitions") return true;
            if(key == u8"title") return true;
            if(key == u8"description") return true;
            if(key == u8"default") return true;
            if(key == u8"deprecated") return true;
            if(key == u8"readOnly") return true;
            if(key == u8"writeOnly") return true;
            if(key == u8"examples") return true;
            if(key == u8"type") return true;
            if(key == u8"enum") return true;
            if(key == u8"const") return true;
            if(key == u8"multipleOf") throw "JSON Schema keyword not implemented: multipleOf";
            if(key == u8"maximum") return true;
            if(key == u8"exclusiveMaximum") return true;
            if(key == u8"minimum") return true;
            if(key == u8"exclusiveMinimum") return true;
            if(key == u8"maxLength") return true;
            if(key == u8"minLength") return true;
            if(key == u8"pattern") return true;
            if(key == u8"format") return true;
            if(key == u8"contentMediaType") return true;
            if(key == u8"contentEncoding") return true;
            if(key == u8"contentSchema") throw "JSON Schema keyword not implemented: contentSchema";
            if(key == u8"items") return true;
            if(key == u8"prefixItems") return true;
            if(key == u8"additionalItems") throw "JSON Schema keyword not implemented: additionalItems";
            if(key == u8"unevaluatedItems") throw "JSON Schema keyword not implemented: unevaluatedItems";
            if(key == u8"contains") return true;
            if(key == u8"minContains") return true;
            if(key == u8"maxContains") return true;
            if(key == u8"maxItems") true;
            if(key == u8"minItems") true;
            if(key == u8"uniqueItems") true;
            if(key == u8"properties") return true;
            if(key == u8"patternProperties") return true;
            if(key == u8"additionalProperties") return true;
            if(key == u8"unevaluatedProperties") throw "JSON Schema keyword not implemented: unevaluatedProperties";
            if(key == u8"required") return true;
            if(key == u8"propertyNames") return true;
            if(key == u8"minProperties") return true;
            if(key == u8"maxProperties") return true;
            if(key == u8"dependentRequired") return true;
            if(key == u8"dependentSchemas") return true;
            if(key == u8"dependencies") throw "JSON Schema keyword not implemented: dependencies";
            if(key == u8"allOf") return true;
            if(key == u8"anyOf") return true;
            if(key == u8"oneOf") return true;
            if(key == u8"not") return true;
            if(key == u8"if") return true;
            if(key == u8"then") return true;
            if(key == u8"else") return true;
            if(key.starts_with(u8"x-")) return true;
            return false;
        };

        constexpr bool is_schema_object(std::u8string_view key){ return key!=u8"properties" && key!=u8"patternProperties" && key!=u8"$defs" && key!=u8"definitions" && key!=u8"dependentSchemas" && key!=u8"$ref";};

        constexpr EDGE_KIND getEdgeKind(std::u8string_view key) {
            if (key == u8"properties") return EDGE_KIND_PROPERTIES;
            if (key == u8"patternProperties") return EDGE_KIND_PATTERN_PROPERTIES;
            if (key == u8"additionalProperties") return EDGE_KIND_ADDITIONAL_PROPERTIES;
            if (key == u8"unevaluatedProperties") return EDGE_KIND_UNEVALUATED_PROPERTIES;
            if (key == u8"definitions" || key == u8"$defs") return EDGE_KIND_DEFINITIONS;
            if (key == u8"$schema") return EDGE_KIND_SCHEMA;
            if (key == u8"$id") return EDGE_KIND_ID;
            if (key == u8"$ref") return EDGE_KIND_REF;
            if (key == u8"$anchor") return EDGE_KIND_ANCHOR;
            if (key == u8"$dynamicAnchor") return EDGE_KIND_DYNAMIC_ANCHOR;
            if (key == u8"$dynamicRef") return EDGE_KIND_DYNAMIC_REF;
            if (key == u8"$vocabulary") return EDGE_KIND_VOCABULARY;
            if (key == u8"$comment") return EDGE_KIND_COMMENT;
            if (key == u8"title") return EDGE_KIND_TITLE;
            if (key == u8"description") return EDGE_KIND_DESCRIPTION;
            if (key == u8"default") return EDGE_KIND_DEFAULT;
            if (key == u8"deprecated") return EDGE_KIND_DEPRECATED;
            if (key == u8"readOnly") return EDGE_KIND_READ_ONLY;
            if (key == u8"writeOnly") return EDGE_KIND_WRITE_ONLY;
            if (key == u8"examples") return EDGE_KIND_EXAMPLES;
            if (key == u8"required") return EDGE_KIND_REQUIRED;
            if (key == u8"type") return EDGE_KIND_TYPE;
            if (key == u8"enum") return EDGE_KIND_ENUM;
            if (key == u8"const") return EDGE_KIND_CONST;
            if (key == u8"multipleOf") return EDGE_KIND_MULTIPLE_OF;
            if (key == u8"maximum") return EDGE_KIND_MAXIMUM;
            if (key == u8"exclusiveMaximum") return EDGE_KIND_EXCLUSIVE_MAXIMUM;
            if (key == u8"minimum") return EDGE_KIND_MINIMUM;
            if (key == u8"exclusiveMinimum") return EDGE_KIND_EXCLUSIVE_MINIMUM;
            if (key == u8"maxLength") return EDGE_KIND_MAX_LENGTH;
            if (key == u8"minLength") return EDGE_KIND_MIN_LENGTH;
            if (key == u8"pattern") return EDGE_KIND_PATTERN;
            if (key == u8"format") return EDGE_KIND_FORMAT;
            if (key == u8"contentMediaType") return EDGE_KIND_CONTENT_MEDIA_TYPE;
            if (key == u8"contentEncoding") return EDGE_KIND_CONTENT_ENCODING;
            if (key == u8"contentSchema") return EDGE_KIND_CONTENT_SCHEMA;
            if (key == u8"items") return EDGE_KIND_ITEMS;
            if (key == u8"prefixItems") return EDGE_KIND_PREFIX_ITEMS;
            if (key == u8"additionalItems") return EDGE_KIND_ADDITIONAL_ITEMS;
            if (key == u8"unevaluatedItems") return EDGE_KIND_UNEVALUATED_ITEMS;
            if (key == u8"contains") return EDGE_KIND_CONTAINS;
            if (key == u8"minContains") return EDGE_KIND_MIN_CONTAINS;
            if (key == u8"maxContains") return EDGE_KIND_MAX_CONTAINS;
            if (key == u8"maxItems") return EDGE_KIND_MAX_ITEMS;
            if (key == u8"minItems") return EDGE_KIND_MIN_ITEMS;
            if (key == u8"uniqueItems") return EDGE_KIND_UNIQUE_ITEMS;
            if (key == u8"propertyNames") return EDGE_KIND_PROPERTY_NAMES;
            if (key == u8"minProperties") return EDGE_KIND_MIN_PROPERTIES;
            if (key == u8"maxProperties") return EDGE_KIND_MAX_PROPERTIES;
            if (key == u8"dependentRequired") return EDGE_KIND_DEPENDENT_REQUIRED;
            if (key == u8"dependentSchemas") return EDGE_KIND_DEPENDENT_SCHEMAS;
            if (key == u8"dependencies") return EDGE_KIND_DEPENDENCIES;
            if (key == u8"oneOf") return EDGE_KIND_ONEOF;
            if (key == u8"anyOf") return EDGE_KIND_ANYOF;
            if (key == u8"allOf") return EDGE_KIND_ALLOF;
            if (key == u8"not") return EDGE_KIND_NOT;
            if (key == u8"if") return EDGE_KIND_IF;
            if (key == u8"then") return EDGE_KIND_THEN;
            if (key == u8"else") return EDGE_KIND_ELSE;
            return EDGE_KIND_AST;
        }

        constexpr size_t parsed_uint(std::u8string_view num_sv){
            size_t val = 0; for (char8_t c : num_sv) val = val * 10 + (c - u8'0');
            return val;
        }

        constexpr double parsed_number(std::u8string_view num_sv) noexcept {
            bool neg = false;
            size_t i = 0;
            if (i < num_sv.size() && num_sv[i] == u8'-') {
                neg = true;
                ++i;
            }
            double val = 0.0;
            while (i < num_sv.size() && num_sv[i] >= u8'0' && num_sv[i] <= u8'9') {
                val = val * 10.0 + static_cast<double>(num_sv[i] - u8'0');
                ++i;
            }
            if (i < num_sv.size() && num_sv[i] == u8'.') {
                ++i;
                double frac = 0.1;
                while (i < num_sv.size() && num_sv[i] >= u8'0' && num_sv[i] <= u8'9') {
                    val += static_cast<double>(num_sv[i] - u8'0') * frac;
                    frac *= 0.1;
                    ++i;
                }
            }
            return neg ? -val : val;
        }

        constexpr bool is_metadata_only_keyword(std::u8string_view key){
             return key==u8"$schema" || key==u8"$id" || key==u8"$comment" || key==u8"$vocabulary" || key==u8"title" || key==u8"description" || key==u8"default" || key==u8"examples" || key==u8"tsType"|| key == u8"uniqueItems" || key.starts_with(u8"x-");
        };

        constexpr void skip_json_value(std::u8string_view jsonBuffer, size_t& cursor) noexcept {
            // 1. Advance past the key's closing quote, ':', and any whitespace
            ++cursor;
            while (cursor < jsonBuffer.size() &&
                (jsonBuffer[cursor] == u8':' || jsonBuffer[cursor] == u8' ' ||
                    jsonBuffer[cursor] == u8'\t' || jsonBuffer[cursor] == u8'\n' || jsonBuffer[cursor] == u8'\r')) {
                ++cursor;
            }
            if (cursor >= jsonBuffer.size()) return;

            const char8_t head = jsonBuffer[cursor];
            if (head == u8'[' || head == u8'{') {
                size_t depth = 0;
                while (cursor < jsonBuffer.size()) {
                    const char8_t c = jsonBuffer[cursor];
                    if (c == u8'"') {
                        ++cursor;
                        while (cursor < jsonBuffer.size() && jsonBuffer[cursor] != u8'"') {
                            if (jsonBuffer[cursor] == u8'\\') ++cursor;
                            ++cursor;
                        }
                    } else if (c == u8'[' || c == u8'{') {
                        ++depth;
                    } else if (c == u8']' || c == u8'}') {
                        --depth;
                        if (depth == 0) {
                            return; // Outer loop's ++cursor will step past closing ']' or '}'
                        }
                    }
                    ++cursor;
                }
            } else if (head == u8'"') {
                ++cursor;
                while (cursor < jsonBuffer.size() && jsonBuffer[cursor] != u8'"') {
                    if (jsonBuffer[cursor] == u8'\\') ++cursor;
                    ++cursor;
                }
                // Outer loop's ++cursor will step past closing '"'
            } else {
                while (cursor + 1 < jsonBuffer.size()) {
                    const char8_t next = jsonBuffer[cursor + 1];
                    if (next == u8',' || next == u8'}' || next == u8']' ||
                        next == u8' ' || next == u8'\t' || next == u8'\n' || next == u8'\r') {
                        return; // Outer loop's ++cursor will land on ',' / '}' / ']'
                    }
                    ++cursor;
                }
            }
        };
        
    };
}
