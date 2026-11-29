#pragma once

namespace nierfw::sdk {
// TODO(reversing): Enemy. AutomataMP identifies enemies by RTTI "class EmBase" (and "class BaAnimal"
// for animals) and exposes EmBase script functions, but no field layout beyond the shared cModel
// transform. Needs: EmBase vtable anchor, HP fields (AutomataMP uses BehaviorAppBase::getHp script
// functions), validation on the current build.
class Enemy {};
} // namespace nierfw::sdk
