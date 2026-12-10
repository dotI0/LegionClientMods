#pragma once

#include <cstdint>

namespace WowLogin
{
    bool PrepareLoginFill(std::uintptr_t image, unsigned build);
    void ResetLoginScreenWatch();
    void FillRememberedLogin(std::uintptr_t state);
}
