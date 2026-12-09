#pragma once

// Internal to the API implementation. Never include from public headers

extern "C"
{
    #include "runtime/engine_runtime.h"
}

namespace Prism
{
    namespace Internal
    {
        // The engine instance behind the static API classes
        ::PrismEngine* GetEngine();
    }
}