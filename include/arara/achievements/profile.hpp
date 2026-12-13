#pragma once
#include "arara/achievements/store.hpp"
#include <istream>
#include <ostream>
namespace arara::achievements {
// Data-only, bounded format. No executable code, paths, archives or credentials.
// Host writes atomically to a user-selected location; preview before import.
void write_profile(std::ostream& output,const ProfileSnapshot& snapshot);
ProfileSnapshot read_profile(std::istream& input);
}
