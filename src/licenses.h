#pragma once
#include <windows.h>
#include <memory>
#include <filesystem>
namespace fpv
{
bool embedded_compliance_available();
void export_embedded_compliance(const std::filesystem::path &destination);
class LicensesWindow
{
  public:
    explicit LicensesWindow(HWND owner);
    ~LicensesWindow();
    void show();
    bool process(MSG &);
    static bool check(const std::filesystem::path &);

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace fpv
