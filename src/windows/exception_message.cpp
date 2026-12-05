#include "windows/exception_message.h"

#include <exception>
#include <format>

#include <winrt/base.h>

namespace vni
{
std::string DescribeCurrentException()
{
    try
    {
        throw;
    }
    catch (const winrt::hresult_error& ex)
    {
        return std::format("{} (0x{:08X})", winrt::to_string(ex.message()), static_cast<unsigned>(ex.code().value));
    }
    catch (const std::exception& ex)
    {
        return ex.what();
    }
    catch (...)
    {
        return "unknown exception";
    }
}
}
