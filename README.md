# Arara Achievements

Independent offline-first achievement subsystem for Arara (Xbox Series S Developer Mode). No mandatory account, network, or official RetroAchievements synchronization. Catalog metadata and executable rules are separate; do not import or redistribute external rules/assets without verified authorization. Progress belongs to a local profile, never to a ROM path or save state. Deleting a game must not delete history.

The first milestone is a portable C++17/SQLite core, with real native event ingestion, persistent profile and catalog records, and host-side tests. Integration into the launcher and emulator forks, UWP validation, catalog collection and the controller-driven UI are separate acceptance gates. See ROADMAP.md once added.
