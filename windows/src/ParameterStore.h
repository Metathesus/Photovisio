#pragma once

#include "Adjustments.h"

#include <optional>
#include <string>

/// Adjustments remembered per file ("Save parameters to DB"), reapplied whenever
/// that file is opened. Stored in Parameters.ini, beside Photovisio.ini (see dataFile in Settings.h).
namespace ParameterStore {

std::optional<Adjustments> load(const std::wstring& path);
void save(const std::wstring& path, const Adjustments& adjustments);
void clear(const std::wstring& path);

}  // namespace ParameterStore
