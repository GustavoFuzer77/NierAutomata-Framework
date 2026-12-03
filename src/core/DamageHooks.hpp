#pragma once

namespace nierfw::core::damage {
// Mid hooks on the instructions that apply damage (anchors EnemyDamage, PlayerDamage, PlayerDamageDirect), feeding
// EventBus::on_damage. A missing anchor only disables its own hook (logged). Call after the anchors are resolved.
void install_hooks();
} // namespace nierfw::core::damage
