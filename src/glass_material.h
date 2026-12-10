#pragma once
#include <d3d11.h>
#include <memory>
#include <string>
namespace fpv
{
// Original static glass material. It never captures the desktop or game.
class GlassMaterial
{
  public:
    GlassMaterial();
    ~GlassMaterial();
    bool draw(ID3D11Device*, ID3D11DeviceContext*, ID3D11RenderTargetView*, int width, int height, float strength) noexcept;
    void reset();
  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Cached BGRA shader background for the native launcher; empty means flat fallback.
const std::string& launcher_glass_pixels(int width, int height) noexcept;
}
