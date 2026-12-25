#pragma once

#include "Adjustments.h"

#include <optional>
#include <string>
#include <vector>

/// Adjustments remembered per file ("Save parameters to DB"), reapplied whenever
/// that file is opened. Stored in Parameters.ini, beside Photovisio.ini (see dataFile in Settings.h).
namespace ParameterStore {

std::wstring location();
std::optional<Adjustments> load(const std::wstring& path, const std::wstring& ini = location());
bool save(const std::wstring& path, const Adjustments& adjustments, const std::wstring& ini = location());
bool clear(const std::wstring& path, const std::wstring& ini = location());
std::vector<std::wstring> paths(const std::wstring& ini = location());
bool missingLocalFile(const std::wstring& path);

}  // namespace ParameterStore
