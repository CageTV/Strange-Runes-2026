#include "PCH.h"
#include "Runes.h"
#include "Debug.h"

namespace
{
	struct FormRow
	{
		const char* name;
		RE::FormID  id;
		const char* plugin;
	};

	constexpr FormRow kForms[] = {
#include "FormTable.inl"
	};

	constexpr FormRow kPlayerForms[] = {
#include "PlayerFormTable.inl"
	};

	std::unordered_map<std::string_view, RE::TESForm*> forms;

	template <class T>
	T* Get(std::string_view a_name)
	{
		const auto it = forms.find(a_name);
		return it != forms.end() && it->second ? it->second->As<T>() : nullptr;
	}

	// Globals the MCM writes
	RE::TESGlobal* castingToggle = nullptr;  // "Allow NPC Casting" (also the condition of the original ability)
	RE::TESGlobal* ffToggle = nullptr;
	RE::TESGlobal* selfToggle = nullptr;
	RE::TESGlobal* concToggle = nullptr;
	RE::TESGlobal* equipToggle = nullptr;  // "Permanent runes"

	bool On(const RE::TESGlobal* a_global) { return a_global && a_global->value != 0.0f; }

	std::unordered_set<RE::SpellItem*> leftRunes;
	std::unordered_set<RE::SpellItem*> rightRunes;

	struct State
	{
		RE::SpellItem* leftSpell = nullptr;
		RE::SpellItem* rightSpell = nullptr;
		RE::SpellItem* leftRune = nullptr;
		RE::SpellItem* rightRune = nullptr;
		bool           leftWard = false;
		bool           rightWard = false;
	};
	std::unordered_map<RE::FormID, State> states;

	void RemoveOne(RE::Actor* a_actor, RE::SpellItem* a_rune, const char* a_why)
	{
		if (Debug::log) {
			Debug::Line(a_actor, std::format("remove '{}' ({}), it was: {}", a_rune->GetName(), a_why, Runes::EffectState(a_actor, a_rune)));
		}
		a_actor->RemoveSpell(a_rune);
	}

	void RemoveHand(RE::Actor* a_actor, const std::unordered_set<RE::SpellItem*>& a_runes, const char* a_why)
	{
		for (auto* rune : a_runes) {
			if (a_actor->HasSpell(rune)) {
				RemoveOne(a_actor, rune, a_why);
			}
		}
	}

	void Remove(RE::Actor* a_actor, RE::SpellItem* a_rune, const char* a_why)
	{
		if (a_rune && a_actor->HasSpell(a_rune)) {
			RemoveOne(a_actor, a_rune, a_why);
		}
	}

	bool Contains(std::string_view a_text, std::string_view a_part)
	{
		return std::search(a_text.begin(), a_text.end(), a_part.begin(), a_part.end(), [](unsigned char a, unsigned char b) {
			return std::tolower(a) == std::tolower(b);
		}) != a_text.end();
	}

	// The part of the rune's editor id between "po3_RUNE_" and "Left"/"Right"; nullptr means no rune
	const char* RuneName(RE::SpellItem* a_spell)
	{
		using AV = RE::ActorValue;
		using Type = RE::EffectSetting::Archetype;

		const auto* costliest = a_spell->GetCostliestEffectItem();
		auto*       effect = costliest ? costliest->baseEffect : nullptr;
		if (!effect) {
			return nullptr;
		}

		const auto& data = effect->data;
		const auto  skill = data.associatedSkill;
		const auto  resist = data.resistVariable;
		const auto  av = data.primaryAV;
		const auto  type = data.archetype;
		const bool  detrimental = effect->IsDetrimental();
		const std::string_view name = a_spell->GetName();

		const auto kw = [&](std::string_view a_id) { return effect->HasKeywordString(a_id); };
		const auto has = [&](std::string_view a_id) {
			auto* keyword = Get<RE::BGSKeyword>(a_id);
			return keyword && effect->HasKeyword(keyword);
		};
		const auto art = [&](std::string_view a_source) {
			auto* source = Get<RE::EffectSetting>(a_source);
			return data.castingArt && source && data.castingArt == source->data.castingArt;
		};
		const auto light = [&](std::string_view a_id) {
			return data.light && data.light == Get<RE::TESObjectLIGH>(a_id);
		};
		const auto shader = [&](std::string_view a_id) {
			return data.effectShader && data.effectShader == Get<RE::TESEffectShader>(a_id);
		};
		const bool poisonAV = av == AV::kPoisonResist || av == AV::kResistDisease;
		const bool wardAV = av == AV::kResistMagic || av == AV::kDamageResist;

		switch (skill) {
		case AV::kDestruction:
			if (art("DLC2WhirlwindCloakFFSelf") || kw("MagicDamageWind")) return "Air";
			if (kw("MagicDamageWater")) return "Water";
			if (kw("MagicDamageEarth")) return "Telekinesis";
			if (type == Type::kAbsorb) return "Drain";
			if (kw("MagicDamageDeath") || kw("xkLichCurse")) return "Reanimate";
			if (kw("MagicDamageNature")) return "Poison";
			if (kw("00SPMagicDamageSun")) return "Sun";
			if (kw("MagicArmorSpell")) {
				if (resist == AV::kResistFire) return "ArmourFire";
				if (resist == AV::kResistFrost) return "ArmourFrost";
				if (resist == AV::kResistShock) return "ArmourShock";
				return "Armour";
			}
			if (av == AV::kResistFire) return detrimental ? "WeaknessFire" : "ArmourFire";
			if (av == AV::kResistFrost) return detrimental ? "WeaknessFrost" : "ArmourFrost";
			if (av == AV::kResistShock) return detrimental ? "WeaknessShock" : "ArmourShock";
			if (poisonAV) return detrimental ? "WeaknessPoison" : "ArmourPoison";
			if (has("MagicDamageFire") && has("MagicDamageFrost") && has("MagicDamageShock")) return "Destruction";
			if (has("MagicDamageFire") || resist == AV::kResistFire || light("MagicLightFireInHand")) return "Fire";
			if (has("MagicDamageFrost") || resist == AV::kResistFrost || light("MagicLightFrostHand01")) return "Frost";
			if (has("MagicDamageShock") || resist == AV::kResistShock || light("MagicLightShockInHand")) return "Shock";
			return "Destruction";

		case AV::kRestoration:
			if (kw("PO3_MagicDamageSun") || shader("DLC1SunFireImpactFXShader") || shader("DLC1SunFireFXShader") || art("DLC1SunLightFFSelf")) return "Sun";
			if (type == Type::kTurnUndead || art("TurnUndeadFFAimed25")) return "TurnUndead";
			if (has("MagicWard")) return "Ward";
			if (resist == AV::kResistDisease || kw("WB_Restoration_Keyword_Damage") || kw("WB_Restoration_Keyword_IsInstakillSpell")) return "Drain";
			if (art("po3_RUNE_MysticHealDummyEffect") || kw("WB_Restoration_Keyword_IsRestoreManaSpell")) return "MysticHeal";
			if (resist == AV::kPoisonResist || kw("WB_Restoration_Keyword_LeechSeed_Health") || kw("WB_Restoration_Keyword_Necroplague")) return "Poison";
			if (wardAV || kw("WB_Restoration_Keyword_IsTapSpell")) return detrimental ? "WeaknessHeals" : "ArmourHeals";
			if (type == Type::kSummonCreature) return "ConjureHeals";
			if (Contains(name, "Cleanse") || Contains(name, "Dispel") || Contains(name, "Silence")) return "Dispel";
			if (type == Type::kBoundWeapon) return "BoundWeapon";
			if (has("MagicDamageFire")) return "Fire";
			if (has("MagicDamageFrost")) return "Frost";
			if (has("MagicDamageShock")) return "Shock";
			return "Heal";

		case AV::kAlteration:
			if (type == Type::kParalysis || has("MagicParalysis")) return Contains(name, "Ash") ? "Sun" : "Paralyse";
			if (art("DLC2WhirlwindCloakFFSelf")) return "Air";
			if (has("MagicArmorSpell") || kw("MAG_MagicShieldSpell") || kw("WB_Buff")) {
				if (av == AV::kResistFire) return "ArmourFire";
				if (av == AV::kResistFrost) return "ArmourFrost";
				if (av == AV::kResistShock) return "ArmourShock";
				if (poisonAV) return "ArmourPoison";
				return "Armour";
			}
			if (kw("MAG_MagicDamageWeakness") || (detrimental && wardAV)) {
				if (av == AV::kResistFire) return "WeaknessFire";
				if (av == AV::kResistFrost) return "WeaknessFrost";
				if (av == AV::kResistShock) return "WeaknessShock";
				if (poisonAV) return "WeaknessPoison";
				return "Weakness";
			}
			return "Alteration";

		case AV::kIllusion:
			if (type == Type::kParalysis || has("MagicParalysis")) return Contains(name, "Ash") || Contains(name, "Cinder") ? "Sun" : "Paralyse";
			if (kw("kDoppelganger") || kw("00SPIgniteMemoriesKYWD")) return "Fire";
			if (type == Type::kInvisibility || art("testPhilInvisibillityFFSelf") || kw("MAG_MagicReflectSpell") || kw("MagicDamageArcane") || kw("WB_Illusion_Keyword_EvilTwin")) return "Invisibility";
			if (kw("WB_Illusion_Keyword_Damage")) return "SoulTrap";
			if (av == AV::kMovementNoiseMult) return "Guide";
			if (type == Type::kDispel || Contains(name, "Dispel") || Contains(name, "Silence") || kw("MAG_MagicInfluenceSilence")) return "Dispel";
			if (av == AV::kMagicka || av == AV::kMagickaRateMult) return "MysticHeal";
			if (wardAV) return detrimental ? "Weakness" : "Armour";
			if (resist == AV::kPoisonResist) return "Poison";
			if (art("InfluenceAggDownFFAimed")) return "Calm";
			if (art("InfluenceAggUpFFAimed")) return "Frenzy";
			return "Illusion";

		case AV::kConjuration:
			if (kw("MagicSummonWind") || kw("MagicSummonWater")) return "ConjureWater";
			if (kw("MagicDamageEarth")) return "ConjureEarth";
			if (has("MagicSummonFire") || kw("WB_Conjure_Detonate") || has("DLC2MagicAshSpawn")) return "ConjureFire";
			if (has("MagicSummonFrost")) return "ConjureFrost";
			if (has("MagicSummonShock")) return "ConjureShock";
			if (has("MagicSummonFamiliar")) return "ConjureFamiliar";
			if (type == Type::kReanimate || has("MagicSummonUndead")) return "Reanimate";
			if (type == Type::kSoulTrap || art("SoulTrapFFActor")) return "SoulTrap";
			if (type == Type::kBoundWeapon) return "BoundWeapon";
			if (type == Type::kBanish || Contains(name, "Banish")) return "Banish";
			if (has("MagicRestoreHealth")) return "Heal";
			return "Conjure";

		default:
			return nullptr;
		}
	}

	bool CanCast(RE::SpellItem* a_spell)
	{
		if (!a_spell || a_spell->effects.empty() || !a_spell->effects[0] || !a_spell->effects[0]->baseEffect) {
			return false;
		}
		const auto& data = a_spell->effects[0]->baseEffect->data;
		return (data.castingType == RE::MagicSystem::CastingType::kFireAndForget && On(ffToggle)) ||
		       (data.castingType == RE::MagicSystem::CastingType::kConcentration && On(concToggle)) ||
		       (data.delivery == RE::MagicSystem::Delivery::kSelf && On(selfToggle));
	}

	RE::SpellItem* Equipped(RE::Actor* a_actor, bool a_left)
	{
		auto* object = a_actor->GetEquippedObject(a_left);
		// Spells only: scrolls derive from SpellItem and the original ignored them for NPCs
		return object && object->Is(RE::FormType::Spell) ? object->As<RE::SpellItem>() : nullptr;
	}

	void Cast(RE::Actor* a_actor, State& a_state, bool a_left, bool a_weaponDraw)
	{
		auto*& spell = a_left ? a_state.leftSpell : a_state.rightSpell;
		spell = Equipped(a_actor, a_left);
		const char* hand = a_left ? "left" : "right";
		if (!spell) {
			Debug::Line(a_actor, std::format("{} hand: no spell (weapon, scroll or empty)", hand));
			return;
		}
		if (!CanCast(spell)) {
			if (Debug::log || Debug::notify) {
				const auto* first = spell->effects.empty() ? nullptr : spell->effects[0];
				const auto* base = first ? first->baseEffect : nullptr;
				Debug::Result(a_actor, std::format("{} '{}' [{:08X}] skipped: cast type {} / delivery {} is off in the MCM (FF={} conc={} self={})",
					hand, spell->GetName(), spell->GetFormID(),
					base ? static_cast<int>(base->data.castingType) : -1, base ? static_cast<int>(base->data.delivery) : -1,
					On(ffToggle), On(concToggle), On(selfToggle)));
			}
			return;
		}
		const char* name = RuneName(spell);
		if (!name) {
			if (Debug::log || Debug::notify) {
				const auto* costliest = spell->GetCostliestEffectItem();
				const auto* base = costliest ? costliest->baseEffect : nullptr;
				Debug::Result(a_actor, std::format("{} '{}' [{:08X}] skipped: no rune for this magic school (skill id {})",
					hand, spell->GetName(), spell->GetFormID(), base ? static_cast<int>(base->data.associatedSkill) : -1));
			}
			return;
		}

		RE::SpellItem* rune = nullptr;
		const bool     ward = std::string_view(name) == "Ward"sv;
		if (ward) {
			if (a_weaponDraw) {
				Debug::Line(a_actor, std::format("{} '{}': ward, waits for the cast", hand, spell->GetName()));
				return;  // would light up the ward on draw
			}
			rune = Get<RE::SpellItem>("po3_RUNE_WardFX");
		} else {
			rune = Get<RE::SpellItem>(std::string("po3_RUNE_") + name + (a_left ? "Left" : "Right"));
		}
		if (!rune) {
			Debug::Result(a_actor, std::format("{} '{}' FAILED: rune form for '{}' is missing", hand, spell->GetName(), name));
			return;
		}

		if (!a_actor->HasSpell(rune)) {
			const bool added = a_actor->AddSpell(rune);
			if (Debug::log || Debug::notify) {
				Debug::Result(a_actor, std::format("{} '{}' [{:08X}] -> rune '{}' {}", hand, spell->GetName(), spell->GetFormID(), name,
					added && a_actor->HasSpell(rune) ? "added" : "FAILED to add"));
			}
		} else if (Debug::log) {
			Debug::Line(a_actor, std::format("{} '{}': rune '{}' already there, {}", hand, spell->GetName(), name, Runes::EffectState(a_actor, rune)));
		}
		(a_left ? a_state.leftRune : a_state.rightRune) = rune;
		if (ward) {
			(a_left ? a_state.leftWard : a_state.rightWard) = true;
		}
	}

	bool IsNPC(RE::Actor* a_actor)
	{
		return a_actor && !a_actor->IsPlayerRef() && a_actor->HasKeywordString("ActorTypeNPC");
	}
}

namespace Runes
{
	// Is the rune ability actually running? Having the spell does not mean it shows
	const char* EffectState(RE::Actor* a_actor, RE::SpellItem* a_rune)
	{
		auto* target = a_actor->AsMagicTarget();
		auto* list = target ? target->GetActiveEffectList() : nullptr;
		const char* result = "NO active effect";
		if (list) {
			for (auto* effect : *list) {
				if (effect && effect->spell == a_rune) {
					if (!effect->flags.any(RE::ActiveEffect::Flag::kInactive)) {
						return "effect active";
					}
					result = "effect INACTIVE (conditions not met or dispelled)";
				}
			}
		}
		return result;
	}

	RE::TESForm* Find(std::string_view a_name)
	{
		const auto it = forms.find(a_name);
		return it != forms.end() ? it->second : nullptr;
	}

	bool LoadForms()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		castingToggle = data->LookupForm<RE::TESGlobal>(0x068858, "StrangeRunes.esp");
		if (!castingToggle) {
			return false;
		}
		int missing = 0;
		for (const auto& row : kForms) {
			auto* form = data->LookupForm(row.id, row.plugin);
			if (!form) {
				SKSE::log::warn("missing form {} ({:06X} in {})", row.name, row.id, row.plugin);
				++missing;
				continue;
			}
			forms.emplace(row.name, form);
			const std::string_view name = row.name;
			if (auto* spell = form->As<RE::SpellItem>(); spell && name.starts_with("po3_RUNE_")) {
				if (name.ends_with("Left")) {
					leftRunes.insert(spell);
				} else if (name.ends_with("Right")) {
					rightRunes.insert(spell);
				} else {  // the ward rune serves both hands
					leftRunes.insert(spell);
					rightRunes.insert(spell);
				}
			}
		}
		ffToggle = Get<RE::TESGlobal>("po3_RUNE_FFSpellsToggleNPC");
		selfToggle = Get<RE::TESGlobal>("po3_RUNE_SelfSpellsToggleNPC");
		concToggle = Get<RE::TESGlobal>("po3_RUNE_ConcSpellsToggleNPC");
		equipToggle = Get<RE::TESGlobal>("po3_RUNE_CastOnEquipToggleNPC");
		// Player forms come after the NPC rune sets are built, so those stay NPC only
		for (const auto& row : kPlayerForms) {
			if (auto* form = data->LookupForm(row.id, row.plugin)) {
				forms.emplace(row.name, form);
			} else {
				SKSE::log::warn("missing form {} ({:06X} in {})", row.name, row.id, row.plugin);
				++missing;
			}
		}
		SKSE::log::info("forms: {} loaded, {} missing, {} left and {} right runes", forms.size(), missing, leftRunes.size(), rightRunes.size());
		return true;
	}

	void OnAnimEvent(RE::Actor* a_actor, Event a_event)
	{
		if (!IsNPC(a_actor)) {
			return;
		}
		if (!On(castingToggle)) {
			Debug::Line(a_actor, "'Allow NPC Casting' is off in the MCM");
			RemoveAll(a_actor, "NPC casting off");
			return;
		}

		if (Debug::log) {
			constexpr const char* kNames[] = { "weapon draw", "begin cast left", "begin cast right", "spell fired left", "spell fired right", "cast stop", "weapon sheathe" };
			Debug::Line(a_actor, std::format("event: {}", kNames[static_cast<int>(a_event)]));
		}

		auto&      state = states[a_actor->GetFormID()];
		const bool onEquip = On(equipToggle);

		switch (a_event) {
		case Event::kWeaponDraw:
			if (onEquip) {
				Cast(a_actor, state, true, true);
				Cast(a_actor, state, false, true);
			}
			break;
		case Event::kBeginCastLeft:
			if (!onEquip || !state.leftRune) {
				Cast(a_actor, state, true, false);
			}
			break;
		case Event::kBeginCastRight:
			// The original tested the LEFT rune here
			if (!onEquip || !state.rightRune) {
				Cast(a_actor, state, false, false);
			}
			break;
		case Event::kSpellFireLeft:
		case Event::kSpellFireRight: {
			const bool left = a_event == Event::kSpellFireLeft;
			auto*      spell = left ? state.leftSpell : state.rightSpell;
			auto*&     rune = left ? state.leftRune : state.rightRune;
			if (spell && !onEquip) {
				const auto* costliest = spell->GetCostliestEffectItem();
				if (costliest && costliest->baseEffect && costliest->baseEffect->data.castingType == RE::MagicSystem::CastingType::kFireAndForget) {
					Remove(a_actor, rune, "spell fired");
					rune = nullptr;
				}
			}
			break;
		}
		case Event::kCastStop: {
			auto* wardRune = Get<RE::SpellItem>("po3_RUNE_WardFX");
			if (state.leftWard) {
				Remove(a_actor, wardRune, "ward cast stopped");
				state.leftRune = nullptr;
				state.leftWard = false;
			}
			if (state.rightWard) {
				Remove(a_actor, wardRune, "ward cast stopped");
				state.rightRune = nullptr;
				state.rightWard = false;
			}
			if (!onEquip) {
				auto*      values = a_actor->AsActorValueOwner();
				const auto max = values->GetPermanentActorValue(RE::ActorValue::kMagicka);
				if (max > 0.0f && values->GetActorValue(RE::ActorValue::kMagicka) / max <= 0.01f) {
					RemoveAll(a_actor, "out of magicka");
				}
			}
			break;
		}
		case Event::kWeaponSheathe:
			if (state.leftRune || state.rightRune) {
				RemoveAll(a_actor, "weapon sheathed");
			}
			break;
		}
	}

	void OnEquip(RE::Actor* a_actor, RE::TESForm* a_object, bool a_equipped)
	{
		if (!IsNPC(a_actor) || !a_object || !a_object->Is(RE::FormType::Spell)) {
			return;
		}
		auto* spell = a_object->As<RE::SpellItem>();
		if (spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) {
			return;  // abilities (the runes themselves) are not hand spells
		}

		if (a_equipped) {
			if (On(castingToggle) && On(equipToggle)) {
				auto& state = states[a_actor->GetFormID()];
				if (Equipped(a_actor, true) == spell) {
					Cast(a_actor, state, true, false);
				} else if (Equipped(a_actor, false) == spell) {
					Cast(a_actor, state, false, false);
				}
			}
			return;
		}

		const auto it = states.find(a_actor->GetFormID());
		if (it == states.end()) {
			return;
		}
		auto& state = it->second;
		if (state.leftSpell == spell && Equipped(a_actor, true) != spell) {
			RemoveHand(a_actor, leftRunes, "spell unequipped");
			state.leftSpell = nullptr;
			state.leftRune = nullptr;
			state.leftWard = false;
		}
		if (state.rightSpell == spell && Equipped(a_actor, false) != spell) {
			RemoveHand(a_actor, rightRunes, "spell unequipped");
			state.rightSpell = nullptr;
			state.rightRune = nullptr;
			state.rightWard = false;
		}
	}

	void RemoveAll(RE::Actor* a_actor, const char* a_why)
	{
		if (!IsNPC(a_actor)) {
			return;
		}
		RemoveHand(a_actor, leftRunes, a_why);
		RemoveHand(a_actor, rightRunes, a_why);
		states.erase(a_actor->GetFormID());
	}

	void Forget()
	{
		states.clear();
	}
}
