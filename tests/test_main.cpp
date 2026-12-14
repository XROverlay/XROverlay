#include "test_framework.hpp"

#include <cstdio>
#include <exception>
#include <string_view>

int main(int iArgc, char** pArgv)
{
    const std::string_view svFilter = iArgc > 1 ? std::string_view{pArgv[1]} : std::string_view{};

    int iRun = 0;
    int iFailed = 0;

    for (const auto& objTest : xrtest::Registry()) {
        if (!svFilter.empty() && objTest.m_svSuite != svFilter) {
            continue;
        }
        ++iRun;
        try {
            objTest.m_fnFn();
            std::printf("[ PASS ] %.*s.%.*s\n", static_cast<int>(objTest.m_svSuite.size()), objTest.m_svSuite.data(),
                        static_cast<int>(objTest.m_svName.size()), objTest.m_svName.data());
        } catch (const xrtest::Failure& objF) {
            ++iFailed;
            std::printf("[ FAIL ] %.*s.%.*s\n         %s:%d: %s\n", static_cast<int>(objTest.m_svSuite.size()), objTest.m_svSuite.data(),
                        static_cast<int>(objTest.m_svName.size()), objTest.m_svName.data(), objF.m_pchFile, objF.m_iLine, objF.m_strMessage.c_str());
        } catch (const std::exception& objE) {
            ++iFailed;
            std::printf("[ FAIL ] %.*s.%.*s\n         exception: %s\n", static_cast<int>(objTest.m_svSuite.size()), objTest.m_svSuite.data(),
                        static_cast<int>(objTest.m_svName.size()), objTest.m_svName.data(), objE.what());
        }
    }

    std::printf("%d run, %d passed, %d failed\n", iRun, iRun - iFailed, iFailed);
    return (iRun == 0 || iFailed != 0) ? 1 : 0;
}
