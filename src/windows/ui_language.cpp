#include <windows.h>

namespace vni
{
bool PreferFrench()
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_FRENCH;
}
}
