#define DOCTEST_CONFIG_TREAT_CHAR_STAR_AS_STRING
#define DOCTEST_CONFIG_USE_STD_HEADERS
#include <doctest/doctest.h>

#include <cstdio>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <ranges>
#include <deque>
#include <chrono>
#include <meta>
#include <string_view>
#include <span>
#include <array>
#include <format>
#include <concepts>
#include <filesystem>
#include <unistd.h>
#include <spawn.h>
#include <sys/wait.h>
#include <atomic>

#define protected public
#include "io/json/Binder.h"
#include "io/tikz/GraphPublisher.h"

#include "graph/container/dynamic_graph.hpp"
#include "graph/views/incidence.hpp"
#include "graph/views/vertexlist.hpp"

#include "metaphrase/GBackusNaurFormation.h"

extern char** environ;

void target_test_environment() {
    std::filesystem::path root = std::filesystem::current_path();
    
    // Resolve clean absolute paths
    std::filesystem::path bin_dir = root / "../cpp_modules/llama/dist/bin";
    std::filesystem::path lib_dir = root / "../cpp_modules/llama/dist/lib";

    // Append to PATH
    const char* old_path = std::getenv("PATH");
    std::string new_path = bin_dir.native_encoded_string() + (old_path ? ":" + std::string(old_path) : "");
    setenv("PATH", new_path.c_str(), 1);

    // Append to LD_LIBRARY_PATH
    const char* old_ld = std::getenv("LD_LIBRARY_PATH");
    std::string new_ld = lib_dir.native_encoded_string() + (old_ld ? ":" + std::string(old_ld) : "");
    setenv("LD_LIBRARY_PATH", new_ld.c_str(), 1);
}

bool validate_gbnf(std::string_view gbnfView, std::string_view jsonContent) {
    static std::atomic<size_t> test_counter{0};
    size_t current_id = test_counter.fetch_add(1, std::memory_order_relaxed);

    std::filesystem::path tmpDir = std::filesystem::temp_directory_path();
    std::string grammarPath = (tmpDir / ("schema_test_" + std::to_string(current_id) + ".gbnf")).native_encoded_string();
    std::string jsonPath = (tmpDir / ("schema_test_" + std::to_string(current_id) + ".json")).native_encoded_string();

    {
        std::ofstream g_file(grammarPath);
        g_file << gbnfView;
    }
    {
        std::ofstream j_file(jsonPath);
        j_file << jsonContent;
    }

    int pipe_fds[2];
    if (pipe(pipe_fds) != 0) {
        std::filesystem::remove(grammarPath);
        std::filesystem::remove(jsonPath);
        return false;
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[0]);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipe_fds[1]);

    std::array<const char*, 4> args = {
        "test-gbnf-validator",
        grammarPath.c_str(),
        jsonPath.c_str(),
        nullptr
    };

    pid_t pid;
    int spawn_result = posix_spawnp(&pid, args[0], &actions, nullptr,
                                    const_cast<char* const*>(args.data()), environ);

    posix_spawn_file_actions_destroy(&actions);
    close(pipe_fds[1]); // Close write end in parent so read() hits EOF when child exits

    if (spawn_result != 0) {
        close(pipe_fds[0]);
        std::filesystem::remove(grammarPath);
        std::filesystem::remove(jsonPath);
        return false;
    }

    std::string output;
    char buf[256];
    ssize_t n = 0;
    while ((n = read(pipe_fds[0], buf, sizeof(buf))) > 0) {
        output.append(buf, static_cast<size_t>(n));
    }
    close(pipe_fds[0]);

    int status;
    waitpid(pid, &status, 0);

    std::filesystem::remove(grammarPath);
    std::filesystem::remove(jsonPath);

    bool exited_ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    bool input_valid = output.find("Input string is valid according to the grammar.") != std::string::npos;

    // Surface actual GBNF grammar syntax errors in test logs while keeping negative JSON checks quiet
    if (!exited_ok && !output.empty()) {
        std::cerr << output;
    }

    return exited_ok && input_valid;
}

TEST_SUITE("compile-time"){

TEST_CASE("test cairns reflection annotations and regex primitives") {
    enum test_flags : uint8_t {
        FLAG_NONE = 0,
        FLAG_A    = 1 << 0,
        FLAG_B    = 1 << 1,
    };

    struct mock_node {
        [[=cairns::skip_print{}]] size_t internal_id = 42;
        [[=cairns::print_label{"req"}]] bool is_required = true;
        [[=cairns::print_bool_when{false}, =cairns::print_label{"closed"}]] bool open = false;
        [[=cairns::print_label{"flags"}, =cairns::bitmask_enum{}]] test_flags flags = static_cast<test_flags>(FLAG_A | FLAG_B);
    };

    constexpr auto graph_view = []() consteval {
        cairns::fixed_stack<std::tuple<size_t, mock_node>, 4> verts{};
        cairns::fixed_stack<std::tuple<size_t, size_t>, 4> edges{};
        verts.emplace(0, mock_node{});
        return cairns::render_graph<512>(verts, edges, 0);
    }();

    static_assert(graph_view.view().find("internal_id") == std::string_view::npos);
    static_assert(graph_view.view().find("req") != std::string_view::npos);
    static_assert(graph_view.view().find("!closed") != std::string_view::npos);
    static_assert(graph_view.view().find("flags=A|B") != std::string_view::npos);

    constexpr auto regex_rule = []() consteval {
        cairns::fixed_string<128> buf{};
        sylvanmats::metaphrase::append_regex_as_quoted_gbnf(buf, u8R"(^[A-Z]+\d+$)");
        return buf;
    }();

    static_assert(regex_rule.view() == R"("\"" [A-Z]+[0-9]+ "\"")");
    CHECK_FALSE(graph_view.view().empty());
    CHECK_FALSE(regex_rule.view().empty());
}

TEST_CASE("test generic primitives"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "type": "object"
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);
    // CHECK_NE(gbnfView.find("id"), std::string_view::npos);
    // CHECK_NE(gbnfView.find("name"), std::string_view::npos);

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"id": 100, "name": "Alice"})"));
  }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}


TEST_CASE("test simple primitives"){
  try{
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "type": "object",
  "properties": {
    "id": { "type": "number" },
    "name": { "type": "string" }
  }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("id"), std::string_view::npos);
    CHECK_NE(gbnfView.find("name"), std::string_view::npos);

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"id": 100, "name": "Alice"})"));
  }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test homogeneous vector"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "tags": {
      "type": "array",
      "items": { "type": "string" }
    }
  },
  "required": ["tags"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation;
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("tags"), std::string_view::npos);
    target_test_environment();
    std::string_view gbnfView2=R"(root   ::= "{" ws "\"tags\"" ws ":" ws string-array "}" ws
string-array ::= "[" ws ( string ( ws "," ws string )* )? ws "]" ws

string ::= "\"" [^"\\]* "\"" ws
ws  ::= [ \t\n\r]*
)";
    CHECK(validate_gbnf(gbnfView, R"({"tags": ["Alice", "Matilda"]})"));
   }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test enumerated colors"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "color": {
      "type": "string",
      "enum": ["red", "amber", "green"]
    }
  },
  "required": ["color"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation;
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("color"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"color": "amber"})"));
   }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test fixed array / tuple"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "point_2d": {
      "type": "array",
      "prefixItems": [
        { "type": "number" },
        { "type": "number" }
      ],
      "items": false
    }
  },
  "required": ["point_2d"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout<<"prefixItems\n" << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("point_2d"), std::string_view::npos);
    CHECK_NE(gbnfView.find("number"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"point_2d": [10.5, 20.0]})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"point_2d": [10.5]})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"point_2d": [10.5, 20.0, 30.0]})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"point_2d": [[0.0, 0.0], [1.0, 1.0]]})"));  }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test optional fields"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "name": { "type": "string" },
    "age": { "type": "integer" }
  },
  "required": ["name"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("name"), std::string_view::npos);
    CHECK_NE(gbnfView.find("age"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"name": "Alice", "age": 100})"));
    CHECK(validate_gbnf(gbnfView, R"({"name": "Alice"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"age": 100})"));
    }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test nested structural dependency"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "user": { "$ref": "#/$defs/SimpleUser" },
    "tags": {
      "type": "array",
      "items": { "type": "string" }
    }
  },
  "required": ["user", "tags"],
  "additionalProperties": false,
  "$defs": {
    "SimpleUser": {
      "type": "object",
      "properties": {
        "id": { "type": "integer" },
        "active": { "type": "boolean" }
      },
      "required": ["id", "active"],
      "additionalProperties": false
    }
  }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("user"), std::string_view::npos);
    CHECK_NE(gbnfView.find("tags"), std::string_view::npos);
    CHECK_NE(gbnfView.find("id"), std::string_view::npos);
    CHECK_NE(gbnfView.find("active"), std::string_view::npos);
    CHECK_NE(gbnfView.find("SimpleUser"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({
  "user": {
    "id": 123,
    "active": true
  },
  "tags": ["Alice", "Matilda"]
})"));
  }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("test polymorphism"){
  try{
    // Ensure static storage duration so the view points to persistent data
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "response": {
      "oneOf": [
        { "$ref": "#/$defs/SuccessPayload" },
        { "$ref": "#/$defs/ErrorPayload" }
      ]
    }
  },
  "required": ["response"],
  "additionalProperties": false,
  "$defs": {
    "SuccessPayload": {
      "type": "object",
      "properties": {
        "status": { "type": "string", "const": "success" },
        "data": { "type": "string" }
      },
      "required": ["status", "data"],
      "additionalProperties": false
    },
    "ErrorPayload": {
      "type": "object",
      "properties": {
        "status": { "type": "string", "const": "error" },
        "code": { "type": "integer" }
      },
      "required": ["status", "code"],
      "additionalProperties": false
    }
  }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("status"), std::string_view::npos);
    CHECK_NE(gbnfView.find("code"), std::string_view::npos);
    CHECK_NE(gbnfView.find("data"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({
  "response": {
    "status": "success",
    "data": "Your operation completed perfectly."
  }
})"));
  }
  catch(std::out_of_range& e){
    std::cout << "out of range "<<e.what()<<std::endl;
  }
  catch(std::exception& e){
    std::cout << "exception "<<e.what()<<std::endl;
  }
}

TEST_CASE("GBNF: Regex Pattern Translation") {
    static constexpr std::u8string_view sample_schema = u8R"({
        "type": "object",
        "properties": {
            "star_wildcard": {
                "type": "string",
                "pattern": "^[^*]*(?:\*[^*]*)?$"
            }
        },
        "required": ["star_wildcard"]
    })";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView<<std::endl;

    CHECK(validate_gbnf(gbnfView, R"({"star_wildcard": "pure_text"})"));
    CHECK(validate_gbnf(gbnfView, R"({"star_wildcard": "text*more_text"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"star_wildcard": "two*many*stars"})")); // Fails regex bounds
}

TEST_CASE("GBNF: Semantic Format Conditional Generation") {
    static constexpr std::u8string_view sample_schema = u8R"({
        "type": "object",
        "properties": {
            "admin_contact": { "type": "string", "format": "email" }
        },
        "required": ["admin_contact"]
    })";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find(R"(\"admin_contact\")"), std::string_view::npos);
    CHECK_NE(gbnfView.find("format-email ::="), std::string_view::npos);

  // std::ofstream gbnfFile("email.gbnf");
  // gbnfFile << gbnfView;
  // gbnfFile.close();

    CHECK(validate_gbnf(gbnfView, R"({"admin_contact": "roger@example.com"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"admin_contact": "not_an_email"})"));
}

TEST_CASE("GBNF: Schema Internal $comment Skipping") {
    static constexpr std::u8string_view sample_schema = u8R"({
        "type": "object",
        "$comment": "This is a top-level schema metadata note that should be ignored.",
        "properties": {
            "build_flag": {
                "type": "boolean",
                "$comment": "Enables experimental compiler optimizations down the road."
            }
        },
        "required": ["build_flag"]
    })";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView<<std::endl;

    // 1. Verify it compiles cleanly in llama.cpp
    // CHECK(validate_gbnf_grammar(gbnf_str));

    // 2. Prove that the structure validates perfectly
    CHECK(validate_gbnf(gbnfView, R"({"build_flag": true})"));
    CHECK(validate_gbnf(gbnfView, R"({"build_flag": false})"));

    // 3. Structural validation check: ensure the literal text "$comment" 
    // never accidentally leaked into the generated GBNF stream rules
    CHECK(gbnfView.find("comment") == std::string_view::npos);
}

TEST_CASE("GBNF: patternProperties Dynamic Key Matching") {
    static constexpr std::u8string_view sample_schema = u8R"({
        "type": "object",
        "patternProperties": {
            "^_[a-zA-Z0-9]+$": { "type": "integer" }
        },
        "additionalProperties": false
    })";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView<<std::endl;

    // 2. Test input variations: Keys starting with an underscore should pass
    CHECK(validate_gbnf(gbnfView, R"({"_id": 101})"));
    CHECK(validate_gbnf(gbnfView, R"({"_status": 200, "_count": 5})"));
    
    // 3. Keys NOT starting with an underscore must fail the grammar layout
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"id": 101})"));
}

TEST_CASE("test jgf 2.0 binding"){
    constexpr char8_t jsonBuffer[] ={
#embed "json-graph-schema_v2.json"
    };
    sylvanmats::metaphrase::GBackusNaurFormation<sizeof(jsonBuffer)> gBackusNaurFormation{};
    static constexpr auto gbnf=gBackusNaurFormation(std::u8string_view(jsonBuffer, sizeof(jsonBuffer)));
    constexpr std::string_view gbnfView=gbnf.view();
    std::cout << gbnfView<<std::endl;
    CHECK_FALSE(gbnfView.empty());
    CHECK_LT(gbnfView.size(), sizeof(gbnf.data));
    CHECK_EQ(gbnfView.find('\0'), std::string_view::npos);

    CHECK_NE(gbnfView.find("root ::= "), std::string_view::npos);
    CHECK_NE(gbnfView.find("node"), std::string_view::npos);
    CHECK_NE(gbnfView.find("edge"), std::string_view::npos);
    CHECK_NE(gbnfView.find("graph"), std::string_view::npos);
    CHECK_NE(gbnfView.find("nodes"), std::string_view::npos);
    CHECK_NE(gbnfView.find("edges"), std::string_view::npos);
    CHECK_NE(gbnfView.find("directedhyperedge"), std::string_view::npos);
    CHECK_NE(gbnfView.find("undirectedhyperedge"), std::string_view::npos);
    CHECK_NE(gbnfView.find("hyperedges"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({
  "graph": {
    "id": "social-network-01",
    "label": "Small Friend Network",
    "directed": true,
    "type": "social",
    "metadata": {},
    "nodes": {
      "node_alice": {
        "label": "Alice",
        "metadata": { "age": 30 }
      },
      "node_bob": {
        "label": "Bob",
        "metadata": { "age": 28 }
      }
    },
    "edges": [
      {
        "source": "node_alice",
        "target": "node_bob",
        "relation": "knows",
        "directed": true,
        "metadata": { "since": "2024-01-15" }
      }
    ]
  }
})"));

  std::ofstream gbnfFile("jgf2.gbnf");
  gbnfFile << gbnfView;
  gbnfFile.close();
}

TEST_CASE("GBNF: array of objects"){
    static constexpr std::u8string_view sample_schema = u8R"({
  "type": "array",
  "items": {
    "type": "object",
    "properties": {
      "type": {
        "type": "string",
        "enum": [
          "id",
          "article-journal"
        ]
      },
      "id": {
        "type": ["string", "number"]
      }
    }
  }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView<<std::endl;

    // 2. Test input variations: Keys starting with an underscore should pass
    CHECK(validate_gbnf(gbnfView, R"([{"id": "doe2024optics"}, {"type": "article-journal"}])"));
}

TEST_CASE("GBNF: Schema Internal examples Skipping") {
    static constexpr std::u8string_view sample_schema = u8R"({
        "type": "object",
        "properties": {
            "user_id": {
                "type": "integer",
                "examples": [101, 204, 509]
            }
        },
        "required": ["user_id"]
    })";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    std::string_view gbnfView = gbnf.view();

    // 2. Ensure it strictly matches any integer, not just the examples
    CHECK(validate_gbnf(gbnfView, R"({"user_id": 101})"));
    CHECK(validate_gbnf(gbnfView, R"({"user_id": 9999})")); // Should pass!

    // 3. Confirm the text "examples" or the literal numbers never leaked into the grammar
    CHECK(gbnfView.find("examples") == std::string_view::npos);
    CHECK(gbnfView.find("9999") == std::string_view::npos);
}

TEST_CASE("test meta of typing") {
  std::string jsonContent=R"({
  "name": "winnow-mr",
  "repository": "https://github.com/DataDriven-CAM/winnow-mr.git",
  "private": null,
  "geometry": [1.0, 20.0, -4.0],
  "scripts": {
    "compilecore": "make -C packages/winnow",
    "devui": "bun --filter winnow-ui dev",
    "buildui": "bun --filter winnow-ui build",
    "testall": "bun test packages/**/*"
  }
})";
  sylvanmats::io::json::Binder jsonBinder;
  jsonBinder(jsonContent);
  CHECK_EQ(graph::num_vertices(jsonBinder.dagGraph), 13);
  CHECK_EQ(graph::num_edges(jsonBinder.dagGraph), 12);
  // jsonBinder.display();
  sylvanmats::io::json::Path jp;
  jp["geometry"]["*"];
  std::vector<double> geometry;
  jsonBinder(jp, [&geometry](const sylvanmats::io::json::JsonValue& v){
    if (auto pVal = std::get_if<double>(&v)) {
        geometry.push_back(*pVal);
    }
  });
  CHECK_EQ(geometry.size(), 3);
  if(geometry.size()==3){
    CHECK_EQ(geometry[0], 1.0);
    CHECK_EQ(geometry[1], 20.0);
    CHECK_EQ(geometry[2], -4.0);
  }
}

TEST_CASE("GBNF: large all-optional object property slices") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "name":        { "type": "string" },
    "version":     { "type": "string" },
    "description": { "type": "string" },
    "main":        { "type": "string" },
    "license":     { "type": "string" },
    "private":     { "type": "boolean" },
    "workspaces":  { "type": "array", "items": { "type": "string" } },
    "scripts":     { "type": "object", "additionalProperties": { "type": "string" } },
    "keywords":    { "type": "array", "items": { "type": "string" } },
    "homepage":    { "type": "string" }
  },
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    CHECK_NE(gbnfView.find("property-slice-"), std::string_view::npos);
    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({})"));
    CHECK(validate_gbnf(gbnfView, R"({"name": "json-thresher", "version": "0.1.0", "private": true})"));
    CHECK(validate_gbnf(gbnfView, R"({"scripts": {"test": "make test"}, "keywords": ["gbnf", "cpp26"]})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"unknown_field": 123})"));
}

TEST_CASE("GBNF: minLength, maxLength, and x-* vendor extensions") {
  std::cout<<"GBNF: minLength, maxLength, and x-* vendor extensions"<<std::endl;
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "name": {
      "type": "string",
      "minLength": 1,
      "maxLength": 10
    },
    "version": {
      "type": "string",
      "minLength": 1,
      "x-intellij-language-injection": "Shell Script"
    },
    "tag": {
      "type": "string",
      "maxLength": 5
    }
  },
  "required": ["name", "version"],
  "additionalProperties": false
})";

    std::cout<<"metaphrase GBackusNaurFormation"<<std::endl;
    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"name": "pkg", "version": "1.0.0"})"));
    CHECK(validate_gbnf(gbnfView, R"({"name": "pkg", "version": "1.0.0", "tag": "alpha"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"name": "", "version": "1.0.0"})"));            // minLength: 1 violated
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"name": "01234567890", "version": "1.0.0"})")); // maxLength: 10 violated
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"name": "pkg", "version": ""})"));              // minLength: 1 violated
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"name": "pkg", "version": "1.0.0", "tag": "abcdef"})")); // maxLength: 5 violated
}

TEST_CASE("GBNF: definitions before root type and properties") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "http://json-schema.org/draft-07/schema#",
  "title": "Definitions first schema",
  "definitions": {
    "person": {
      "type": "object",
      "properties": {
        "name": { "type": "string" }
      },
      "required": ["name"],
      "additionalProperties": false
    }
  },
  "type": "object",
  "properties": {
    "author": { "$ref": "#/definitions/person" },
    "version": { "type": "string" }
  },
  "required": ["author"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"author": {"name": "Jane"}, "version": "1.0.0"})"));
    CHECK(validate_gbnf(gbnfView, R"({"author": {"name": "Jane"}})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"version": "1.0.0"})"));
}

TEST_CASE("GBNF: minimum and maximum numeric bounds") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "port": {
      "type": "integer",
      "minimum": 1,
      "maximum": 65535
    },
    "retries": {
      "type": "integer",
      "minimum": 0
    },
    "ratio": {
      "type": "number",
      "minimum": 0,
      "maximum": 1
    }
  },
  "required": ["port", "retries", "ratio"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"port": 8080, "retries": 0, "ratio": 0.75})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"port": -1, "retries": 0, "ratio": 0.5})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"port": 8080, "retries": -2, "ratio": 0.5})"));
}

TEST_CASE("GBNF: allOf object composition") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "definitions": {
    "identifiable": {
      "type": "object",
      "properties": {
        "id": { "type": "string" }
      },
      "required": ["id"]
    },
    "timestamped": {
      "type": "object",
      "properties": {
        "createdAt": { "type": "string", "format": "date-time" }
      },
      "required": ["createdAt"]
    }
  },
  "allOf": [
    { "$ref": "#/definitions/identifiable" },
    { "$ref": "#/definitions/timestamped" },
    {
      "type": "object",
      "properties": {
        "label": { "type": "string" }
      }
    }
  ]
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"id": "node-1", "createdAt": "2026-12-07T23:00:00Z"})"));
    CHECK(validate_gbnf(gbnfView, R"({"id": "node-1", "createdAt": "2026-12-07T23:00:00Z", "label": "root"})"));
}

TEST_CASE("GBNF: if-then-else conditional branching") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "kind": { "enum": ["local", "remote"] },
    "path": { "type": "string" },
    "url":  { "type": "string", "format": "uri" }
  },
  "required": ["kind"],
  "if": {
    "properties": { "kind": { "const": "remote" } }
  },
  "then": {
    "required": ["url"]
  },
  "else": {
    "required": ["path"]
  }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"kind": "remote", "url": "https://github.com"})"));
    CHECK(validate_gbnf(gbnfView, R"({"kind": "local", "path": "packages/winnow"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"kind": "remote", "path": "packages/winnow"})")); // remote requires "url", not "path"
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"kind": "local", "url": "https://example.com"})"));  // local requires "path", not "url"
}

TEST_CASE("GBNF: minProperties and maxProperties object bounds") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "minProperties": 1,
  "maxProperties": 2,
  "additionalProperties": { "type": "string" }
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"a": "1"})"));
    CHECK(validate_gbnf(gbnfView, R"({"a": "1", "b": "2"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({})"));                              // minProperties: 1 violated
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"a": "1", "b": "2", "c": "3"})")); // maxProperties: 2 violated
}

TEST_CASE("GBNF: dependentRequired and dependentSchemas") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "name": { "type": "string" },
    "credit_card": { "type": "string" },
    "billing_address": { "type": "string" }
  },
  "required": ["name"],
  "dependentRequired": {
    "credit_card": ["billing_address"]
  },
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"name": "Alice"})"));
    CHECK(validate_gbnf(gbnfView, R"({"name": "Alice", "credit_card": "4111", "billing_address": "123 Main St"})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"name": "Alice", "credit_card": "4111"})")); // missing billing_address
}

TEST_CASE("GBNF: propertyNames pattern and array contains") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "type": "object",
  "properties": {
    "env": {
      "type": "object",
      "propertyNames": { "pattern": "^[A-Z_]+$" },
      "additionalProperties": { "type": "string" }
    },
    "roles": {
      "type": "array",
      "items": { "type": "string" },
      "contains": { "const": "admin" }
    }
  },
  "required": ["env", "roles"],
  "additionalProperties": false
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"env": {"BUILD_MODE": "release"}, "roles": ["user", "admin"]})"));
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"env": {"buildMode": "release"}, "roles": ["user", "admin"]})")); // lowercase key fails propertyNames
    CHECK_FALSE(validate_gbnf(gbnfView, R"({"env": {"BUILD_MODE": "release"}, "roles": ["user", "guest"]})")); // missing "admin"
}

TEST_CASE("GBNF: metadata annotations, dollar anchor, and not") {
    static constexpr std::u8string_view sample_schema = u8R"({
  "$schema": "https://json-schema.org",
  "$defs": {
    "node": {
      "$anchor": "nodeAnchor",
      "type": "object",
      "properties": {
        "id": { "type": "string", "readOnly": true },
        "legacy": { "type": "string", "deprecated": true },
        "payload": {
          "type": "string",
          "contentEncoding": "base64",
          "contentMediaType": "application/json"
        }
      },
      "required": ["id"],
      "not": { "required": ["legacy"] },
      "additionalProperties": false
    }
  },
  "$ref": "#nodeAnchor"
})";

    sylvanmats::metaphrase::GBackusNaurFormation<sample_schema.size()> gBackusNaurFormation{};
    static constexpr auto gbnf = gBackusNaurFormation(sample_schema);
    constexpr std::string_view gbnfView = gbnf.view();
    std::cout << gbnfView << std::endl;

    target_test_environment();
    CHECK(validate_gbnf(gbnfView, R"({"id": "n1", "payload": "e30="})"));
}

}
