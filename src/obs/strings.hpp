// Locale helpers: every UI string goes through obs_module_text().
#pragma once

#include <obs-module.h>

#include <QString>

namespace rp {

inline QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

} // namespace rp
