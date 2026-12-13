#pragma once
#include "arara/achievements/store.hpp"
#include <istream>
namespace arara::achievements {
struct CatalogPackage {
    std::string source, reuse_evidence, revision;
    MetadataCatalog metadata;
};
// Parses a bounded data-only package. Provenance text is not authentication.
// Host must approve its source, integrity and revision before importing.
CatalogPackage read_catalog(std::istream& input);
}
