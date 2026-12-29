// Copyright 2026 Dolphin Emulator Project
// Copyright 2026 PalindromicBreadLoaf (palindromicbreadloaf@tuta.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "VideoBackends/Deko3D/DKShaderCompiler.h"

#include <algorithm>
#include <cstdlib>
#include <list>
#include <mutex>
#include <string>
#include <string_view>

#include <uam2rt.h>

#include "Common/Logging/Log.h"

#include "VideoBackends/Deko3D/Constants.h"

#include "VideoCommon/ShaderCompileUtils.h"
#include "VideoCommon/Spirv.h"

namespace Deko3D::ShaderCompiler
{
namespace
{
constexpr char GLSL_VERSION[] = "#version 450 core\n";

constexpr char INCLUDE_EXTENSION[] = "#extension GL_ARB_shading_language_include : enable\n";

static_assert(TEXEL_BUFFER_BINDING_BASE == 16, "TEXEL_BUFFER_BINDING below is out of date");
constexpr char SHADER_HEADER[] = R"(
  #define ATTRIBUTE_LOCATION(x) layout(location = x)
  #define FRAGMENT_OUTPUT_LOCATION(x) layout(location = x)
  #define FRAGMENT_OUTPUT_LOCATION_INDEXED(x, y) layout(location = x, index = y)
  #define UBO_BINDING(packing, x) layout(packing, binding = (x - 1))
  #define SAMPLER_BINDING(x) layout(binding = x)
  #define TEXEL_BUFFER_BINDING(x) layout(binding = (x + 16))
  #define SSBO_BINDING(x) layout(std430, binding = x)
  #define VARYING_LOCATION(x) layout(location = x)
  #define FORCE_EARLY_Z layout(early_fragment_tests) in

  // hlsl to glsl function translation
  #define API_VULKAN 1
  #define float2 vec2
  #define float3 vec3
  #define float4 vec4
  #define uint2 uvec2
  #define uint3 uvec3
  #define uint4 uvec4
  #define int2 ivec2
  #define int3 ivec3
  #define int4 ivec4
  #define frac fract
  #define lerp mix

  // These were changed in Vulkan/SPIR-V
  #define gl_VertexID gl_VertexIndex
  #define gl_InstanceID gl_InstanceIndex
)";

constexpr char COMPUTE_SHADER_HEADER[] = R"(
  #define UBO_BINDING(packing, x) layout(packing, binding = (x - 1))
  #define SAMPLER_BINDING(x) layout(binding = x)
  #define TEXEL_BUFFER_BINDING(x) layout(binding = (x + 16))
  #define IMAGE_BINDING(format, x) layout(format, binding = x)

  #define API_VULKAN 1
  #define float2 vec2
  #define float3 vec3
  #define float4 vec4
  #define uint2 uvec2
  #define uint3 uvec3
  #define uint4 uvec4
  #define int2 ivec2
  #define int3 ivec3
  #define int4 ivec4
  #define frac fract
  #define lerp mix
)";

Uam2rtStage StageToUam2rt(ShaderStage stage)
{
  switch (stage)
  {
  case ShaderStage::Vertex:
    return Uam2rtStage_Vertex;
  case ShaderStage::Geometry:
    return Uam2rtStage_Geometry;
  case ShaderStage::Pixel:
    return Uam2rtStage_Fragment;
  case ShaderStage::Compute:
    return Uam2rtStage_Compute;
  default:
    return Uam2rtStage_Vertex;
  }
}

std::optional<SPIRV::CodeVector> CompileToSpirv(ShaderStage stage, std::string_view source,
                                                VideoCommon::ShaderIncluder* shader_includer)
{
  constexpr auto spv_version = glslang::EShTargetSpv_1_0;
  switch (stage)
  {
  case ShaderStage::Vertex:
    return SPIRV::CompileVertexShader(source, APIType::Vulkan, spv_version, shader_includer);
  case ShaderStage::Geometry:
    return SPIRV::CompileGeometryShader(source, APIType::Vulkan, spv_version, shader_includer);
  case ShaderStage::Pixel:
    return SPIRV::CompileFragmentShader(source, APIType::Vulkan, spv_version, shader_includer);
  case ShaderStage::Compute:
    return SPIRV::CompileComputeShader(source, APIType::Vulkan, spv_version, shader_includer);
  default:
    return std::nullopt;
  }
}

std::mutex s_compile_mutex;
bool s_uam2rt_initialized = false;

constexpr size_t MAX_CACHE_BYTES = 8 * 1024 * 1024;
constexpr size_t MAX_CACHE_ENTRIES = 128;
struct CachedShader
{
  ShaderStage stage;
  std::string source;
  std::vector<u8> binary;

  size_t Size() const { return sizeof(*this) + source.capacity() + binary.capacity(); }
};
std::list<CachedShader> s_cache;
size_t s_cache_bytes = 0;

}  // namespace

void Initialize()
{
  std::lock_guard guard(s_compile_mutex);
  s_cache.clear();
  s_cache_bytes = 0;
  if (!s_uam2rt_initialized)
  {
    s_uam2rt_initialized = uam2rt_init();
    if (!s_uam2rt_initialized)
      ERROR_LOG_FMT(VIDEO, "drako3d: uam2rt_init() failed");
  }
}

void Shutdown()
{
  std::lock_guard guard(s_compile_mutex);
  s_cache.clear();
  s_cache_bytes = 0;
  if (s_uam2rt_initialized)
  {
    uam2rt_exit();
    s_uam2rt_initialized = false;
  }
}

std::optional<std::vector<u8>> CompileShader(ShaderStage stage, std::string_view source,
                                             VideoCommon::ShaderIncluder* shader_includer,
                                             std::string_view name)
{
  const std::string_view header =
      stage == ShaderStage::Compute ? COMPUTE_SHADER_HEADER : SHADER_HEADER;

  const bool has_includes =
      shader_includer != nullptr && source.find("#include") != std::string_view::npos;

  std::string full_source;
  full_source.reserve(std::size(GLSL_VERSION) + std::size(INCLUDE_EXTENSION) + header.size() +
                      source.size());
  full_source.append(GLSL_VERSION);
  if (has_includes)
    full_source.append(INCLUDE_EXTENSION);
  full_source.append(header);
  full_source.append(source);

  std::lock_guard guard(s_compile_mutex);
  if (!s_uam2rt_initialized)
  {
    s_uam2rt_initialized = uam2rt_init();
    if (!s_uam2rt_initialized)
    {
      ERROR_LOG_FMT(VIDEO, "drako3d: uam2rt_init() failed for '{}'", name);
      return std::nullopt;
    }
  }

  const auto cached = std::ranges::find_if(s_cache, [&](const CachedShader& entry) {
    return entry.stage == stage && entry.source == full_source;
  });
  if (cached != s_cache.end())
  {
    s_cache.splice(s_cache.begin(), s_cache, cached);
    return cached->binary;
  }

  const auto spv = CompileToSpirv(stage, full_source, shader_includer);
  if (!spv || spv->empty())
  {
    ERROR_LOG_FMT(VIDEO, "drako3d: failed to compile '{}' to SPIR-V", name);
    return std::nullopt;
  }

  size_t dksh_size = 0;
  char* log = nullptr;
  void* dksh = uam2rt_compile_spirv(spv->data(), spv->size(), StageToUam2rt(stage), "main", nullptr,
                                    0, &dksh_size, &log);

  const bool have_log = log != nullptr && log[0] != '\0';
  if (!dksh)
  {
    ERROR_LOG_FMT(VIDEO, "drako3d: uam2rt rejected '{}':\n{}", name,
                  have_log ? log : "(no diagnostics)");
    std::free(log);
    return std::nullopt;
  }

  if (have_log)
    WARN_LOG_FMT(VIDEO, "drako3d: uam2rt warnings for '{}':\n{}", name, log);
  std::free(log);

  const auto* bytes = static_cast<const u8*>(dksh);
  std::vector<u8> blob(bytes, bytes + dksh_size);
  std::free(dksh);

  const size_t cache_bytes = sizeof(CachedShader) + full_source.capacity() + blob.capacity();
  if (cache_bytes <= MAX_CACHE_BYTES)
  {
    while (!s_cache.empty() &&
           (s_cache_bytes + cache_bytes > MAX_CACHE_BYTES || s_cache.size() >= MAX_CACHE_ENTRIES))
    {
      s_cache_bytes -= s_cache.back().Size();
      s_cache.pop_back();
    }
    s_cache.push_front({stage, std::move(full_source), blob});
    s_cache_bytes += s_cache.front().Size();
  }
  return blob;
}
}  // namespace Deko3D::ShaderCompiler
