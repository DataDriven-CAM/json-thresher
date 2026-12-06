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
        [[=cairns::skip_print{}]] source_location object_source_location;
        
        // --- Direct GBNF Grammar Properties ---
        bool is_ref=false;
        [[=cairns::print_label{"req"}]] bool is_required = false;               // Marked true when named in parent's "required" array
        [[=cairns::print_bool_when{false}, =cairns::print_label{"closed"}]] bool additional_properties = true;      // Set false by "additionalProperties": false
        bool additional_items = true;
        [[=cairns::print_label{"type"}, =cairns::bitmask_enum{}]] SCHEMA_TYPE type_mask = SCHEMA_TYPE::SCHEMA_TYPE_ANY;
        size_t min_items = 0;                   // Array lower bound ("minItems")
        size_t max_items = std::numeric_limits<size_t>::max(); // Array upper bound ("maxItems")
        size_t min_length = 0;                  // String lower bound ("minLength")
        size_t max_length = std::numeric_limits<size_t>::max(); // String upper bound ("maxLength")
        std::u8string_view pattern{};           // Regex constraint ("pattern" or "format")
        std::u8string_view format{};
        std::u8string_view const_value{};
        [[=cairns::skip_print{}]]cairns::fixed_stack<enum_literal, 32> enum_values{};
        [[=cairns::skip_print{}]] size_t rule_id = 0; // Target vertex ID used in `property-slice-<rule_id>` / `pattern-key-<rule_id>`
        bool is_array=false;
        [[=cairns::skip_print{}]] bool is_sliced = false;

        size_t enum_count = 0;
        bool enum_overflow = false;

        constexpr void append_enum_literal(std::u8string_view literal, bool is_string) noexcept {
            if (enum_count < enum_values.size()) {
                enum_values[enum_count++] = enum_literal{literal, is_string};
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
    if (obj.enum_count > 0 && !obj.enum_overflow) {
        if (obj.enum_count > 1) out += "( ";
        for (size_t i = 0; i < obj.enum_count; ++i) {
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
        if (obj.enum_count > 1) out += " )";
        return;
    }

        uint8_t bits = static_cast<uint8_t>(obj.type_mask);
        if (bits == 0) {
            out += "value";
            return;
        }

        bool multi = (std::popcount(bits) > 1);
        if (multi) out += "( ";

        bool first = true;
        if (has_type(obj.type_mask, SCHEMA_TYPE_STRING)) {
            emit_string_constraint(obj);
            first = false;
        }

        auto emit_one = [&](SCHEMA_TYPE flag, std::string_view rule) {
            if (has_type(obj.type_mask, flag)) {
                if (!first) out += " | ";
                out += rule;
                first = false;
            }
        };

        emit_one(SCHEMA_TYPE_INTEGER, "integer");
        emit_one(SCHEMA_TYPE_NUMBER,  "number");
        emit_one(SCHEMA_TYPE_BOOLEAN, "boolean");
        emit_one(SCHEMA_TYPE_NULL,    "\"null\"");

        if (multi) out += " )";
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

        if ((incoming_edge == EDGE_KIND::EDGE_KIND_ONEOF || incoming_edge == EDGE_KIND::EDGE_KIND_ANYOF) &&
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
        if (has_type(obj.type_mask, SCHEMA_TYPE_OBJECT)) {
            if (child_count == 0 && obj.additional_properties) {
                // Open object with no declared properties -> delegate directly to built-in `object` rule
                out += "object";
            } else {
                out += "\"{\" ws ";
                obj_stack.emplace(0, false, false, 0, out.size());
            }
        } else if (has_type(obj.type_mask, SCHEMA_TYPE_ARRAY)) {
            out += "\"[\" ws ";
            if (obj.additional_items) {
                out += "( ";
            }
            array_stack.emplace(out.size(), size_t{0}, false);
        } else if (obj.enum_count > 0 || obj.type_mask != SCHEMA_TYPE_ANY || child_count == 0) {
            emit_primitive_type(obj);
        }
    }

    template <typename EdgeTuple>
    constexpr cairns::dfs_control on_edge(
        size_t u, size_t v, const EdgeTuple& e_data,
        size_t /*edge_idx*/, size_t /*total_edges*/
    ) noexcept {
        incoming_edge = std::get<2>(e_data);
        if (incoming_edge == EDGE_KIND::EDGE_KIND_PROPERTIES &&
            v < vertices.size() && std::get<1>(vertices[v]).is_sliced &&
            !obj_stack.empty()) {
            auto& st = obj_stack.back();
            st.current_opt_start = out.size();
            out += "property-slice-";
            out.append_uint(v);
            if (st.opt_count < 64) {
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

        if (!combinator_stack.empty()) {
            size_t branches = combinator_stack.back();
            combinator_stack.pop();
            if (branches > 0) {
                out += " )";
            }
        }

        if(entered_via == EDGE_KIND_PATTERN_PROPERTIES)return;
        // Close object or array container
        if (has_type(obj.type_mask, SCHEMA_TYPE_OBJECT)) {
            if (!(child_count == 0 && obj.additional_properties)) {
                if (!obj_stack.empty()) {
                object_emit_state& st = obj_stack.back();
                    if (st.has_add_prop_schema && st.add_prop_start <= out.size()) {
                        std::string_view val_rule = out.view().substr(st.add_prop_start, out.size() - st.add_prop_start);
                        out += " ( \",\" ws string ws \":\" ws ";
                        out += val_rule;
                        out += " )* )?";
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
                            tmp += " ) ( \",\" ws ( ";
                            for (size_t i = 0; i < n; ++i) {
                                if (i > 0) tmp += " | ";
                                auto sp = st.opt_spans[i];
                                tmp += out.view().substr(sp.start, sp.end - sp.start);
                            }
                            tmp += " ) )* )?";
                        }
                        out.length = st.props_start;//truncate(st.props_start); // Or set length = st.props_start
                        out += tmp.view();
                    }
                    obj_stack.pop();
                }
                out += " ws \"}\"";
            }
        } else if (has_type(obj.type_mask, SCHEMA_TYPE_ARRAY)) {
            array_emit_state st{};
            if (!array_stack.empty()) {
                st = array_stack.back();
                array_stack.pop();
            }

            if (st.prefix_count > 0 && !obj.additional_items) {
                out += " ws \"]\"";
            } else if (child_count == 0 || st.item_start >= out.size()) {
                out += "value ( \",\" ws value )* )? ws \"]\"";
            } else {
                std::string_view item_rule = out.view().substr(st.item_start, out.size() - st.item_start);
                out += " ( \",\" ws ";
                out += item_rule;
                out += " )* )? ws \"]\"";
            }
        }

        // Close optional property wrapper if entered via EDGE_KIND_PROPERTIES and not required
        if (entered_via == EDGE_KIND::EDGE_KIND_PROPERTIES && !obj.is_required && !obj_stack.empty()) {
            auto& st = obj_stack.back();
            if (st.has_required_before) {
                out += " )?";
            } else if (st.opt_count < 64) {
                st.opt_spans[st.opt_count++] = prop_span{st.current_opt_start, out.size()};
            }
        }

        // Terminate top-level GBNF rule line
        if (obj.parent_id == 0) {
            out += "\n";
        }
    }
};

    template <size_t BufferSize>
    class GBackusNaurFormation{
        private:
        static constexpr size_t MaxNodes = std::max(size_t{128}, BufferSize / 16);
        static constexpr size_t TotalRuleSlots = MaxNodes * 3;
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
                            || parentStack.back().edge_kind==EDGE_KIND_ONEOF|| parentStack.back().edge_kind==EDGE_KIND_ANYOF)
                        edge_kind=parentStack.back().edge_kind;
                    if (edge_kind == EDGE_KIND_AST) {
                        edge_kind = getEdgeKind(current_key);
                    }
                    while(parentStack.back().edge_kind==EDGE_KIND_DEFINITIONS && parentStack.size()>1)parentStack.pop();
                    size_t parent_id=parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(edge_kind == EDGE_KIND_PATTERN_PROPERTIES) ? MODE_REGEXKEY : (edge_kind==EDGE_KIND_PROPERTIES) ? MODE_DATAKEY : MODE_SCHEMA;
                    const bool is_literal_key_mode = (schemaContext == MODE_DATAKEY || schemaContext == MODE_REGEXKEY);
                    const bool creates_vertex = is_schema_object(current_key) &&
                        (is_literal_key_mode ||
                        parentStack.back().edge_kind == EDGE_KIND_ITEMS ||
                        parentStack.back().edge_kind == EDGE_KIND_ADDITIONAL_PROPERTIES ||
                        parentStack.back().edge_kind == EDGE_KIND_PREFIX_ITEMS ||
                        parentStack.back().edge_kind == EDGE_KIND_ONEOF ||
                        parentStack.back().edge_kind == EDGE_KIND_ANYOF ||
                        !is_schema_keyword(current_key));

                    if (creates_vertex) {
                        vertices.emplace(idx1, jobject{.obj_type = JSON_OBJECT, .context = schemaContext, .id = idx1, .parent_id = parent_id, .key = current_key, .value = jsonBuffer.substr(cursor, 1), .depth = parentStack.size()});
                        if (idx1 > 0) {
                            edges.emplace(parent_id, idx1, edge_kind, schemaContext);
                            if (edge_kind == EDGE_KIND_DEFINITIONS || firstObject) {
                                ref_table.insert(current_key, idx1);
                                rule_symbol_names[idx1] = current_key;
                            }
                        }
                        parentStack.emplace(idx1, parentStack.size(), EDGE_KIND_AST, MODE_SCHEMA, true);
                    } else {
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
                        for (size_t vid = 0; vid < vertices.size(); vid++) {
                            if (owner_id == std::get<1>(vertices[vid]).parent_id) {
                                std::get<1>(vertices[vid]).is_required = pendingRequired.anyOf([&](const auto& req) {
                                    return req.owner_vertex_id == owner_id && req.key == std::get<1>(vertices[vid]).key;
                                });
                            }
                        }
                        while (!pendingRequired.empty() && pendingRequired.back().owner_vertex_id == owner_id) {
                            pendingRequired.pop();
                        }
                    }

                    parentStack.pop();
                    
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
                    if(is_literal_key_mode || edge_kind == EDGE_KIND_PREFIX_ITEMS || !is_schema_keyword(current_key))
                        parentStack.emplace(std::get<1>(vertices.back()).id, parentStack.size(), edge_kind, schemaContext, is_schema_object(current_key), true);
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
                    parentStack.pop();
                }
                else if(jsonBuffer[cursor]=='"'){
                    cursor++;
                    size_t startOffset=cursor;
                    size_t c=0;
                    while(cursor<jsonBuffer.size() && jsonBuffer[cursor]!='"'){if(jsonBuffer[cursor]=='\\'){cursor++;};cursor++;c++;};
                    if(std::get<1>(vertices[parentStack.back().vertex_id]).obj_type==JSON_ARRAY || parentStack.back().is_array){
                        size_t idx1 = vertices.size();
                        std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                        EDGE_KIND edge_kind=getEdgeKind(std::get<1>(vertices[parentStack.back().vertex_id]).key);
                        if(parentStack.back().edge_kind==EDGE_KIND_REQUIRED || parentStack.back().edge_kind==EDGE_KIND_TYPE || parentStack.back().edge_kind==EDGE_KIND_ENUM)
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
                        else if(edge_kind==EDGE_KIND_ENUM){
                            std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(startOffset, cursor - startOffset), true);
                        }
                        // else if(edge_kind==EDGE_KIND_ITEMS){
                        //     std::get<1>(vertices[parentStack.back().vertex_id]).type_mask|=parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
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
                        if (!parentStack.empty() && (parentStack.back().is_array)) {
                            if(parentStack.back().edge_kind == EDGE_KIND_REQUIRED){
                                pendingRequired.emplace(
                                    parentStack.back().vertex_id,
                                    jsonBuffer.substr(startOffset, cursor - startOffset)
                                );
                            } else if (parentStack.back().edge_kind == EDGE_KIND_TYPE) {
                                std::get<1>(vertices[parentStack.back().vertex_id]).type_mask |= parse_schema_type_token(jsonBuffer.substr(startOffset, cursor - startOffset));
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
                                while(parentStack.size()>1)parentStack.pop();
                                parentStack.back().edge_kind=edge_kind;
                            }
                            else if(!is_literal_key_mode && edge_kind==EDGE_KIND_ITEMS){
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
                        SCHEMA_CONTEXT schemaContext=(current_key==u8"patternProperties") ? MODE_REGEXKEY : (!parentStack.empty() && current_key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                        const bool is_literal_key_mode = (schemaContext == MODE_DATAKEY || schemaContext == MODE_REGEXKEY);
                        if (edge_kind!=EDGE_KIND_PROPERTIES && (current_key == u8"$schema" || current_key == u8"$id" || current_key == u8"$comment" || current_key == u8"title" || current_key == u8"description"
                              || current_key == u8"tsType" || current_key == u8"examples" || current_key == u8"vocabulary" || current_key == u8"default")) {
                            cursor++;
                            if (current_key == u8"examples" || current_key == u8"default") {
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
                        if(edge_kind==EDGE_KIND_REF){
                            //schemaContext=MODE_SCHEMA;
                            if(jsonBuffer.substr(startOffset, cursor - startOffset).starts_with(u8"#/definitions/"))startOffset+=14;
                            else if(jsonBuffer.substr(startOffset, cursor - startOffset).starts_with(u8"#/$defs/"))startOffset+=8;
                            std::get<1>(vertices[parentStack.back().vertex_id]).value=jsonBuffer.substr(startOffset, cursor - startOffset);
                            std::get<1>(vertices[parentStack.back().vertex_id]).is_ref=true;
                            parentStack.back().edge_kind=edge_kind;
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
                        else if(is_literal_key_mode || edge_kind==EDGE_KIND_PROPERTIES || edge_kind==EDGE_KIND_PATTERN_PROPERTIES || edge_kind==EDGE_KIND_REF || edge_kind==EDGE_KIND_TYPE || !is_schema_keyword(current_key)){
                            vertices.emplace(idx1, jobject{.obj_type=JSON_STRING, .context=schemaContext, .id=idx1, .parent_id=parent_id, .key=current_key, .value=jsonBuffer.substr(startOffset, cursor - startOffset), .depth=parentStack.size()});
                            edges.emplace(parent_id, idx1, edge_kind, schemaContext);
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
                    double val{};
                    std::u8string_view current_key = (keyEnd > keyStart) ? jsonBuffer.substr(keyStart, keyEnd - keyStart) : u8"";
                    size_t parent_id=parentStack.empty() ? 0 : parentStack.back().vertex_id;
                    SCHEMA_CONTEXT schemaContext=(!parentStack.empty() && std::get<1>(vertices[parentStack.back().vertex_id]).key==u8"properties") ? MODE_DATAKEY : MODE_SCHEMA;
                    EDGE_KIND edge_kind=parentStack.empty() ? EDGE_KIND_AST : getEdgeKind(current_key);
                    if(parentStack.back().is_array && edge_kind==EDGE_KIND_ENUM){
                        std::get<1>(vertices[parentStack.back().vertex_id]).append_enum_literal(jsonBuffer.substr(keyStart, keyEnd - keyStart), false);
                    }
                    if(hitPeriod){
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

            // Set the final edge size bounds explicitly
            // edges.current_size = raw_edges.size();

            // Populate the final edges table in a single linear pass.
            // Because we use the pre-calculated offsets, all edges share the same source 
            // are automatically written into a perfectly contiguous block!
            // for (size_t i = 0; i < raw_edges.size(); ++i) {
            //     size_t src = raw_edges[i].source;
            //     size_t dest = raw_edges[i].destination;
                
            //     size_t target_slot = edge_offsets[src];
            //     edge_offsets[src]++;
            //     edges[target_slot] = std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>{src, dest, raw_edges[i].edge_kind, raw_edges[i].context};
            // }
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
            if(key == u8"$anchor") throw "JSON Schema keyword not implemented: $anchor";
            if(key == u8"$dynamicAnchor") throw "JSON Schema keyword not implemented: $dynamicAnchor";
            if(key == u8"$dynamicRef") throw "JSON Schema keyword not implemented: $dynamicRef";
            if(key == u8"$vocabulary") return true;
            if(key == u8"$comment") return true;
            if(key == u8"$defs") return true;
            if(key == u8"definitions") return true;
            if(key == u8"title") return true;
            if(key == u8"description") return true;
            if(key == u8"default") return true;
            if(key == u8"deprecated") throw "JSON Schema keyword not implemented: deprecated";
            if(key == u8"readOnly") throw "JSON Schema keyword not implemented: readOnly";
            if(key == u8"writeOnly") throw "JSON Schema keyword not implemented: writeOnly";
            if(key == u8"examples") return true;
            if(key == u8"type") return true;
            if(key == u8"enum") return true;
            if(key == u8"const") return true;
            if(key == u8"multipleOf") throw "JSON Schema keyword not implemented: multipleOf";
            if(key == u8"maximum") throw "JSON Schema keyword not implemented: maximum";
            if(key == u8"exclusiveMaximum") throw "JSON Schema keyword not implemented: exclusiveMaximum";
            if(key == u8"minimum") throw "JSON Schema keyword not implemented: minimum";
            if(key == u8"exclusiveMinimum") throw "JSON Schema keyword not implemented: exclusiveMinimum";
            if(key == u8"maxLength") throw "JSON Schema keyword not implemented: maxLength";
            if(key == u8"minLength") throw "JSON Schema keyword not implemented: minLength";
            if(key == u8"pattern") return true;
            if(key == u8"format") return true;
            if(key == u8"contentMediaType") throw "JSON Schema keyword not implemented: contentMediaType";
            if(key == u8"contentEncoding") throw "JSON Schema keyword not implemented: contentEncoding";
            if(key == u8"contentSchema") throw "JSON Schema keyword not implemented: contentSchema";
            if(key == u8"items") return true;
            if(key == u8"prefixItems") return true;
            if(key == u8"additionalItems") throw "JSON Schema keyword not implemented: additionalItems";
            if(key == u8"unevaluatedItems") throw "JSON Schema keyword not implemented: unevaluatedItems";
            if(key == u8"contains") throw "JSON Schema keyword not implemented: contains";
            if(key == u8"minContains") throw "JSON Schema keyword not implemented: minContains";
            if(key == u8"maxContains") throw "JSON Schema keyword not implemented: maxContains";
            if(key == u8"maxItems") throw "JSON Schema keyword not implemented: maxItems";
            if(key == u8"minItems") throw "JSON Schema keyword not implemented: minItems";
            if(key == u8"uniqueItems") throw "JSON Schema keyword not implemented: uniqueItems";
            if(key == u8"properties") return true;
            if(key == u8"patternProperties") return true;
            if(key == u8"additionalProperties") return true;
            if(key == u8"unevaluatedProperties") throw "JSON Schema keyword not implemented: unevaluatedProperties";
            if(key == u8"required") return true;
            if(key == u8"propertyNames") throw "JSON Schema keyword not implemented: propertyNames";
            if(key == u8"minProperties") throw "JSON Schema keyword not implemented: minProperties";
            if(key == u8"maxProperties") throw "JSON Schema keyword not implemented: maxProperties";
            if(key == u8"dependentRequired") throw "JSON Schema keyword not implemented: dependentRequired";
            if(key == u8"dependentSchemas") throw "JSON Schema keyword not implemented: dependentSchemas";
            if(key == u8"dependencies") throw "JSON Schema keyword not implemented: dependencies";
            if(key == u8"allOf") throw "JSON Schema keyword not implemented: allOf";
            if(key == u8"anyOf") return true;
            if(key == u8"oneOf") return true;
            if(key == u8"not") throw "JSON Schema keyword not implemented: not";
            if(key == u8"if") throw "JSON Schema keyword not implemented: if";
            if(key == u8"then") throw "JSON Schema keyword not implemented: then";
            if(key == u8"else") throw "JSON Schema keyword not implemented: else";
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

        constexpr std::u8string_view getPrimitiveName(OBJECT_TYPE type) {
            switch (type) {
                case JSON_STRING: return u8"string";
                case JSON_NUMBER: return u8"number";
                case JSON_INTEGER: return u8"integer";
                case JSON_BOOLEAN: return u8"boolean";
                case JSON_NULL: return u8"null";
                default: return u8"";
            }
        }

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr std::u8string_view findType(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx)
        // {
        //     std::u8string_view type = u8"";
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t w = std::get<1>(edges[inner_edge]);
        //         const auto& w_obj = std::get<1>(vertices[w]);
        //         if(type.empty() && (w_obj.key == u8"type" || std::get<2>(edges[inner_edge])==EDGE_KIND_TYPE)){
        //             type=w_obj.value;
        //             if(w_obj.obj_type==JSON_ARRAY){
        //                 size_t inner_w_edge = edge_start_idx[w];
        //                 size_t x = std::get<1>(edges[inner_w_edge]);
        //                 const auto& x_obj = std::get<1>(vertices[x]);
        //                 type=x_obj.value;
        //             }
        //         }
        //         current_edge_idx++;
        //     }
        //     return type;
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr std::u8string_view find(std::u8string_view key, EDGE_KIND kind, const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx, cairns::fixed_map<std::u8string_view, size_t, VCapacity>& ref_table, std::array<std::u8string_view, MaxNodes>& rule_symbol_names)
        // {
        //     std::u8string_view value = u8"";
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t w = std::get<1>(edges[inner_edge]);
        //         const auto& w_obj = std::get<1>(vertices[w]);
        //         if(value.empty() && (w_obj.key == key || std::get<2>(edges[inner_edge])==kind)){
        //             if(size_t* r=nullptr; (r = ref_table.find(w_obj.value)) && std::get<2>(edges[inner_edge]) == EDGE_KIND_REF && false){
        //                 value=std::get<1>(vertices[*r]).value;
        //                 // rule_symbol_names[*r]=w_obj.value;
        //             }
        //             else
        //                 value=w_obj.value;
        //             if(w_obj.obj_type==JSON_ARRAY){
        //                 size_t inner_w_edge = edge_start_idx[w];
        //                 size_t x = std::get<1>(edges[inner_w_edge]);
        //                 const auto& x_obj = std::get<1>(vertices[x]);
        //                 value=x_obj.value;
        //             }
        //         }
        //         current_edge_idx++;
        //     }
        //     return value;
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr std::u8string_view findItems(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx, cairns::fixed_map<std::u8string_view, size_t, VCapacity>& ref_table, std::array<std::u8string_view, MaxNodes>& rule_symbol_names)
        // {
        //     std::u8string_view items = u8"";
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t v = std::get<1>(edges[inner_edge]);
        //         const auto& v_obj = std::get<1>(vertices[v]);
        //         if(std::get<2>(edges[inner_edge]) == EDGE_KIND_ITEMS){
        //             if(size_t* r=nullptr; (r = ref_table.find(v_obj.key)) && std::get<2>(edges[inner_edge]) == EDGE_KIND_REF && false){
        //                 items=std::get<1>(vertices[*r]).key;
        //                 // rule_symbol_names[*r]=v_obj.key;
        //             }
        //             else
        //                 items=v_obj.value;
        //             break;
        //         }
        //         current_edge_idx++;
        //     }
        //     return items;
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr std::u8string_view findAdditionalProperties(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx,cairns::fixed_map<std::u8string_view, size_t, VCapacity>& ref_table, std::array<std::u8string_view, MaxNodes>& rule_symbol_names)
        // {
        //     std::u8string_view additionalProperties = u8"";
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t v = std::get<1>(edges[inner_edge]);
        //         const auto& v_obj = std::get<1>(vertices[v]);
        //         if(std::get<2>(edges[inner_edge]) == EDGE_KIND_ADDITIONAL_PROPERTIES){
        //             if(size_t* r=nullptr;(r = ref_table.find(v_obj.value)) &&  false){
        //                 additionalProperties=std::get<1>(vertices[*r]).key;
        //                 // rule_symbol_names[*r]=v_obj.key;
        //             }
        //             else
        //                 additionalProperties=v_obj.value;
        //             break;
        //         }
        //         current_edge_idx++;
        //     }
        //     return additionalProperties;
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr void findRequiredArray(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx, cairns::fixed_stack<std::u8string_view, 128>& required_array)
        // {
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t w = std::get<1>(edges[inner_edge]);
        //         const auto& w_obj = std::get<1>(vertices[w]);
        //         if(std::get<2>(edges[inner_edge]) == EDGE_KIND_REQUIRED){
        //             required_array.emplace(w_obj.value);
        //         }
        //         current_edge_idx++;
        //     }
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr void findEnumerationArray(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx, cairns::fixed_stack<std::u8string_view, 128>& enumerated_array)
        // {
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t w = std::get<1>(edges[inner_edge]);
        //         const auto& w_obj = std::get<1>(vertices[w]);
        //         if(std::get<2>(edges[inner_edge]) == EDGE_KIND_ENUM){
        //             enumerated_array.emplace(w_obj.value);
        //         }
        //         current_edge_idx++;
        //     }
        // };

        // template<size_t VCapacity, size_t ECapacity>
        // constexpr void findPrefixItemsArray(const size_t u, std::array<size_t, VCapacity>& child_counts,
        //     const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
        //     const cairns::fixed_stack<std::tuple<size_t, size_t, EDGE_KIND, SCHEMA_CONTEXT>, ECapacity>& edges,
        //     const std::array<size_t, VCapacity>& edge_start_idx, cairns::fixed_stack<std::u8string_view, 128>& prefix_items_array)
        // {
        //     size_t current_edge_idx = 0;
        //     while(current_edge_idx<child_counts[u]){
        //         size_t inner_edge = edge_start_idx[u] + current_edge_idx;
        //         size_t v = std::get<1>(edges[inner_edge]);
        //         const auto& v_obj = std::get<1>(vertices[v]);
        //         if(std::get<2>(edges[inner_edge]) == EDGE_KIND_PREFIX_ITEMS){
        //             size_t current_edge_v_idx = 0;
        //             while(current_edge_v_idx<child_counts[v]){
        //                 size_t inner_v_edge = edge_start_idx[v] + current_edge_v_idx;
        //                 size_t v = std::get<1>(edges[inner_v_edge]);
        //                 const auto& w_obj = std::get<1>(vertices[v]);
        //                 prefix_items_array.emplace(w_obj.value);
        //                 current_edge_v_idx++;
        //             }
        //         }
        //         current_edge_idx++;
        //     }
        // };

        template<size_t VCapacity>
        constexpr size_t resolve_ref_pointer(
            const cairns::fixed_stack<std::tuple<size_t, jobject>, VCapacity>& vertices,
            std::u8string_view ref_path
        ) {
            // Stripping the leading #/ if present
            if (ref_path.starts_with(u8"#/")) {
                ref_path.remove_prefix(2);
            }

            // A standard JSON pointer uses '/' as a structural delimiter.
            // For flat schema architectures, the final segment is typically the target key.
            size_t last_slash = ref_path.find_last_of('/');
            std::u8string_view target_key = (last_slash == std::u8string_view::npos)
                                        ? ref_path 
                                        : ref_path.substr(last_slash + 1);

            // Scan vertices to find the matching definition anchor node
            for (size_t i = 0; i < vertices.size(); i++) {
                const auto& obj = std::get<1>(vertices[i]);
                if (obj.key == target_key) {
                    return obj.id; // Return matching vertex index
                }
            }

            return 0; // Fallback to root if unresolvable
        };

        constexpr std::string_view sanitize_rule_name(std::u8string_view u8key) {
            // Cast the u8 string view to a standard string view for manipulation
            std::string_view key(reinterpret_cast<const char*>(u8key.data()), u8key.size());
            if (key.starts_with("#/")) {
                size_t last_slash = key.find_last_of('/');
                if (last_slash != std::string_view::npos) {
                    return key.substr(last_slash + 1);
                }
            }
            return key;
        }

    };
}
