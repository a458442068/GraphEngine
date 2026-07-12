#include "graph_engine/shader/slang_compiler.hpp"

#include <slang-com-ptr.h>
#include <slang.h>

#include <cstring>
#include <stdexcept>
#include <string>

namespace graph_engine::shader {
namespace {

std::string diagnostics(slang::IBlob* blob) {
    if (!blob) return {};
    return {static_cast<const char*>(blob->getBufferPointer()), blob->getBufferSize()};
}

void check(SlangResult result, slang::IBlob* diagnostic, const char* operation) {
    if (SLANG_FAILED(result)) throw std::runtime_error(std::string(operation) + ": " + diagnostics(diagnostic));
}

} // namespace

std::vector<std::uint32_t> SlangCompiler::compile_spirv(std::string_view source,
                                                        std::string_view entry_point) const {
    try {
    Slang::ComPtr<slang::IGlobalSession> global;
    check(slang::createGlobalSession(global.writeRef()), nullptr, "create Slang global session");
    slang::TargetDesc target{};
    target.format = SLANG_SPIRV;
    target.profile = global->findProfile("spirv_1_5");
    slang::SessionDesc description{};
    description.targets = &target;
    description.targetCount = 1;
    Slang::ComPtr<slang::ISession> session;
    check(global->createSession(description, session.writeRef()), nullptr, "create Slang session");

    Slang::ComPtr<slang::IBlob> diagnostic;
    const std::string source_string(source);
    auto* module = session->loadModuleFromSourceString("graph_engine_module", "graph_engine.slang",
                                                        source_string.c_str(), diagnostic.writeRef());
    if (!module) throw std::runtime_error("load Slang module: " + diagnostics(diagnostic));
    Slang::ComPtr<slang::IEntryPoint> entry;
    check(module->findEntryPointByName(std::string(entry_point).c_str(), entry.writeRef()), nullptr,
          "find Slang entry point");
    slang::IComponentType* components[]{module, entry.get()};
    Slang::ComPtr<slang::IComponentType> program;
    diagnostic.setNull();
    check(session->createCompositeComponentType(components, 2, program.writeRef(), diagnostic.writeRef()),
          diagnostic, "compose Slang program");
    Slang::ComPtr<slang::IBlob> code;
    diagnostic.setNull();
    check(program->getEntryPointCode(0, 0, code.writeRef(), diagnostic.writeRef()), diagnostic,
          "compile Slang SPIR-V");
    if (code->getBufferSize() % sizeof(std::uint32_t) != 0) throw std::runtime_error("invalid SPIR-V size");
    std::vector<std::uint32_t> result(code->getBufferSize() / sizeof(std::uint32_t));
    std::memcpy(result.data(), code->getBufferPointer(), code->getBufferSize());
    return result;
    } catch (...) {
        const char* message = slang_getLastInternalErrorMessage();
        throw std::runtime_error(message && *message ? message : "Slang internal error without diagnostics");
    }
}

} // namespace graph_engine::shader
