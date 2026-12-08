#pragma once

#include <window/WindowEvent.h>
#include <window/config/defaults.h>
#include <window/config/macros.h>
#include <window/core/Display.h>
#include <window/core/Window.h>
#include <window/core/error.h>
#include <window/declarations/concepts.h>
#include <window/declarations/enums.h>
#include <window/declarations/structs.h>
#include <window/export.h>
#include <window/options.h>
#include <window/platform/WindowHandle.h>
#include <window/platform/options.h>
#include <window/utils/AnyLiveResizeObserverRef.h>
#include <window/utils/AnyWakeableRef.h>
#include <window/utils/EventDrainView.h>
#include <window/utils/enum_flags.h>

LCF_WINDOW_EXPORT
namespace lcf::win {

[[nodiscard]] LCF_WINDOW_API int version() noexcept;

} // namespace lcf::win
