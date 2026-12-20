#include "DxcCompiler.h"

#include <windows.h>
#include <d3dcompiler.h>
#include <dxcapi.h>

#include <cstring>
#include <stdexcept>
#include <vector>

namespace redline::dxc {
namespace {

using Microsoft::WRL::ComPtr;

struct State {
    bool tried = false;
    bool ok = false;
    std::string why;
    std::string version;
    HMODULE module = nullptr;
    ComPtr<IDxcUtils> utils;
    ComPtr<IDxcCompiler3> compiler;
    DxcCreateInstanceProc create = nullptr;
};

State& state()
{
    static State s;
    return s;
}

std::wstring widen(const char* s)
{
    std::wstring w;
    for (; s && *s; ++s)
        w.push_back(wchar_t(static_cast<unsigned char>(*s)));
    return w;
}

} // namespace

bool load(std::string& why)
{
    State& s = state();
    if (!s.tried) {
        s.tried = true;
        // dxil.dll signs the compiled shaders: without it DXC makes unsigned
        // DXIL that Direct3D refuses, so both must be there.
        HMODULE dxil = LoadLibraryW(L"dxil.dll");
        s.module = LoadLibraryW(L"dxcompiler.dll");
        if (!dxil || !s.module) {
            s.why = !s.module ? "dxcompiler.dll not found next to the game" : "dxil.dll not found next to the game";
        } else {
            auto create = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(s.module, "DxcCreateInstance"));
            s.create = create;
            if (!create || FAILED(create(CLSID_DxcUtils, IID_PPV_ARGS(&s.utils))) ||
                FAILED(create(CLSID_DxcCompiler, IID_PPV_ARGS(&s.compiler)))) {
                s.why = "dxcompiler.dll did not start";
            } else {
                s.ok = true;
                s.version = "DXC";
                ComPtr<IDxcVersionInfo> info;
                UINT32 major = 0, minor = 0;
                if (SUCCEEDED(s.compiler.As(&info)) && SUCCEEDED(info->GetVersion(&major, &minor)))
                    s.version += " " + std::to_string(major) + "." + std::to_string(minor);
            }
        }
    }
    why = s.why;
    return s.ok;
}

std::string version()
{
    return state().version;
}

ComPtr<ID3DBlob> compile(const std::string& source, const char* entry, const char* target,
                         const D3D_SHADER_MACRO* defines)
{
    State& s = state();
    if (!s.ok)
        throw std::runtime_error("DXC is not loaded");
    // HLSL 2018 rules: the language the shaders were written in for FXC
    // (2021 changes vector && / || and some implicit conversions).
    std::vector<std::wstring> text = {L"-E", widen(entry), L"-T", widen(target), L"-HV", L"2018"};
#if defined(_DEBUG)
    text.push_back(L"-Od");
    text.push_back(L"-Zi");
    text.push_back(L"-Qembed_debug");
#else
    text.push_back(L"-O3");
#endif
    for (const D3D_SHADER_MACRO* d = defines; d && d->Name; ++d) {
        text.push_back(L"-D");
        text.push_back(widen(d->Name) + L"=" + widen(d->Definition ? d->Definition : "1"));
    }
    std::vector<LPCWSTR> args;
    for (const std::wstring& t : text)
        args.push_back(t.c_str());

    // One compiler per thread: shaders are compiled side by side at start-up,
    // and a DXC compiler object must not be used by two threads at once.
    thread_local ComPtr<IDxcCompiler3> threadCompiler;
    if (!threadCompiler && (!s.create || FAILED(s.create(CLSID_DxcCompiler, IID_PPV_ARGS(&threadCompiler)))))
        throw std::runtime_error("DXC could not make a compiler for this thread");

    DxcBuffer buffer{source.data(), source.size(), DXC_CP_UTF8};
    ComPtr<IDxcResult> result;
    HRESULT status = threadCompiler->Compile(&buffer, args.data(), UINT32(args.size()), nullptr, IID_PPV_ARGS(&result));
    if (SUCCEEDED(status))
        result->GetStatus(&status);
    ComPtr<IDxcBlob> object;
    if (SUCCEEDED(status))
        status = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr);
    if (FAILED(status) || !object || object->GetBufferSize() == 0) {
        std::string msg = std::string("Shader ") + entry + " (" + target + ") did not compile with DXC";
        ComPtr<IDxcBlobUtf8> errors;
        if (result && SUCCEEDED(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr)) && errors &&
            errors->GetStringLength() > 0)
            msg += ":\n" + std::string(errors->GetStringPointer(), errors->GetStringLength());
        throw std::runtime_error(msg);
    }
    // Hand it back as an ordinary ID3DBlob, like FXC's output.
    ComPtr<ID3DBlob> blob;
    if (FAILED(D3DCreateBlob(object->GetBufferSize(), &blob)))
        throw std::runtime_error("Out of memory copying a compiled shader");
    std::memcpy(blob->GetBufferPointer(), object->GetBufferPointer(), object->GetBufferSize());
    return blob;
}

} // namespace redline::dxc
