#include "PCH.h"
#include "PlayerRunes.h"
#include "Debug.h"

namespace
{
	using AV = RE::ActorValue;
	using Type = RE::EffectSetting::Archetype;

	constexpr int kLeft = 0;
	constexpr int kRight = 1;
	constexpr const char* kHandName[] = { "left", "right" };

	struct Hand
	{
		RE::TESForm*   source = nullptr;  // the spell or scroll the rune was made for
		bool           scroll = false;
		RE::SpellItem* rune = nullptr;
		bool           ward = false;
		std::uint32_t  casts = 0;  // lets a delayed removal notice a newer cast
	};

	std::array<Hand, 2> hands;
	bool                currentlyDual = false;
	std::uint32_t       generation = 0;  // bumped on load: pending delayed work is dropped

	RE::SpellItem*  ability = nullptr;  // added by the MCM; the runes only work while the player has it
	RE::BGSKeyword* handKeywords[2]{};

	template <class T>
	T* Get(std::string_view a_name)
	{
		auto* form = Runes::Find(a_name);
		return form ? form->As<T>() : nullptr;
	}

	bool On(std::string_view a_global)
	{
		const auto* global = Get<RE::TESGlobal>(a_global);
		return global && global->value != 0.0f;
	}

	RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }

	bool Enabled() { return ability && Player()->HasSpell(ability); }

	bool GraphBool(const char* a_name)
	{
		bool value = false;
		return Player()->GetGraphVariableBool(a_name, value) && value;
	}

	bool DualCasting() { return On("po3_RUNE_DualCastRunesToggle") && GraphBool("IsCastingDual"); }

	// Run on the main thread after a delay, unless a game was loaded in between
	void Later(int a_milliseconds, std::function<void()> a_work)
	{
		std::thread([a_milliseconds, work = std::move(a_work), started = generation]() mutable {
			std::this_thread::sleep_for(std::chrono::milliseconds(a_milliseconds));
			SKSE::GetTaskInterface()->AddTask([work = std::move(work), started] {
				if (started == generation) {
					work();
				}
			});
		}).detach();
	}

	RE::EffectSetting* Costliest(RE::MagicItem* a_item)
	{
		const auto* effect = a_item ? a_item->GetCostliestEffectItem() : nullptr;
		return effect ? effect->baseEffect : nullptr;
	}

	bool Contains(std::string_view a_text, std::string_view a_part)
	{
		return std::search(a_text.begin(), a_text.end(), a_part.begin(), a_part.end(), [](unsigned char a, unsigned char b) {
			return std::tolower(a) == std::tolower(b);
		}) != a_text.end();
	}

	// The part of the rune's editor id between "po3_RUNE_" and "Left"/"Right"/"Ritual"; nullptr means no rune
	const char* RuneName(RE::MagicItem* a_item, RE::EffectSetting* a_effect)
	{
		const auto& data = a_effect->data;
		const auto  skill = data.associatedSkill;
		const auto  resist = data.resistVariable;
		const auto  av = data.primaryAV;
		const auto  type = data.archetype;
		const bool  detrimental = a_effect->IsDetrimental();
		const std::string_view name = a_item->GetName();

		const auto kw = [&](std::string_view a_id) { return a_effect->HasKeywordString(a_id); };
		const auto has = [&](std::string_view a_id) {
			auto* keyword = Get<RE::BGSKeyword>(a_id);
			return keyword && a_effect->HasKeyword(keyword);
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
			if (has("MagicRune")) {
				if (has("MagicDamageFrost") || kw("MagicDamageWind") || kw("MagicDamageWater")) return "FrostRune";
				if (has("MagicDamageShock")) return "ShockRune";
				if (kw("MagicDamageEarth")) return "EarthRune";
				return "FireRune";
			}
			if (art("DLC2WhirlwindCloakFFSelf") || kw("MagicDamageWind")) return "Air";
			if (kw("MagicDamageWater")) return "Water";
			if (kw("MagicDamageEarth") || type == Type::kGrabActor) return "Telekinesis";
			if (type == Type::kAbsorb || has("MagicVampireDrain") || has("DLC1VampireDrainEffect")) return "Drain";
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
			if (has("MagicWard")) return "Ward";
			if (has("MagicDamageFire") && has("MagicDamageFrost") && has("MagicDamageShock")) return "Destruction";
			if (has("MagicDamageFire") || resist == AV::kResistFire || light("MagicLightFireInHand")) return "Fire";
			if (has("MagicDamageFrost") || resist == AV::kResistFrost || light("MagicLightFrostHand01")) return "Frost";
			if (has("MagicDamageShock") || resist == AV::kResistShock || light("MagicLightShockInHand")) return "Shock";
			return "Destruction";

		case AV::kRestoration:
			if (kw("PO3_MagicDamageSun") || shader("DLC1SunFireImpactFXShader") || shader("DLC1SunFireFXShader") || art("DLC1SunLightFFSelf")) return "Sun";
			if (type == Type::kTurnUndead || has("MagicTurnUndead") || art("TurnUndeadFFAimed25")) return "TurnUndead";
			if (has("MagicWard")) return "Ward";
			if (resist == AV::kResistDisease || kw("WB_Restoration_Keyword_Damage") || kw("WB_Restoration_Keyword_IsInstakillSpell")) return "Drain";
			if (art("po3_RUNE_MysticHealDummyEffect") || kw("WB_Restoration_Keyword_IsRestoreManaSpell")) return "MysticHeal";
			if (has("MagicRune") && resist == AV::kPoisonResist) return "PoisonRune";
			if (resist == AV::kPoisonResist || kw("WB_Restoration_Keyword_LeechSeed_Health") || kw("WB_Restoration_Keyword_Necroplague")) return "Poison";
			if (wardAV || kw("WB_Restoration_Keyword_IsTapSpell")) return detrimental ? "WeaknessHeals" : "ArmourHeals";
			if (type == Type::kSummonCreature) return "ConjureHeals";
			if (Contains(name, "Cleanse") || Contains(name, "Dispel") || Contains(name, "Silence")) return "Dispel";
			if (type == Type::kBoundWeapon) return "BoundWeapon";
			if (has("MagicDamageFire")) return "Fire";
			if (has("MagicDamageFrost")) return "Frost";
			if (has("MagicDamageShock")) return "Shock";
			if (type == Type::kLight) return "Light";
			return "Heal";

		case AV::kAlteration:
			if (type == Type::kParalysis || has("MagicParalysis")) {
				if (has("MagicRune")) return "AshRune";
				return Contains(name, "Ash") ? "Sun" : "Paralyse";
			}
			if (art("DLC2WhirlwindCloakFFSelf")) return "Air";
			if (type == Type::kDetectLife || art("DetectLifeFriendInteriorSelfFF")) return "DetectLife";
			if (type == Type::kSlowTime || kw("MagicSlowTime")) return "Guide";
			if (type == Type::kTelekinesis || type == Type::kGrabActor || kw("MAG_MagicDamageWeapon") || kw("MAG_MagicLockSpell") ||
				kw("MAG_MagicWeightSpell") || kw("WB_Alteration_Orb")) return "Telekinesis";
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
			if (type == Type::kLight || art("LightFFSelf")) return "Light";
			return "Alteration";

		case AV::kIllusion:
			if (has("MagicRune") && has("MagicInfluenceFrenzy")) return "FrenzyRune";
			if (type == Type::kParalysis || has("MagicParalysis")) return Contains(name, "Ash") || Contains(name, "Cinder") ? "Sun" : "Paralyse";
			if (kw("kDoppelganger") || kw("00SPIgniteMemoriesKYWD")) return "Fire";
			if (type == Type::kInvisibility || art("testPhilInvisibillityFFSelf") || kw("MAG_MagicReflectSpell") || kw("MagicDamageArcane") || kw("WB_Illusion_Keyword_EvilTwin")) return "Invisibility";
			if (kw("WB_Illusion_Keyword_Damage") || kw("WB_Illusion_Keyword_AnticasterDuration") || kw("WB_Illusion_Keyword_AnticasterInstant")) return "SoulTrap";
			if (type == Type::kDetectLife || art("DetectLifeFriendInteriorSelfFF")) return "DetectLife";
			if (type == Type::kDispel || Contains(name, "Dispel") || Contains(name, "Silence") || Contains(name, "Mind Twist") || kw("MAG_MagicInfluenceSilence")) return "Dispel";
			if (type == Type::kGuide || av == AV::kMovementNoiseMult) return "Guide";
			if (av == AV::kMagicka || av == AV::kMagickaRateMult) return "MysticHeal";
			if (wardAV) return detrimental ? "Weakness" : "Armour";
			if (resist == AV::kPoisonResist) return "Poison";
			if (type == Type::kCalm || type == Type::kRally || art("InfluenceAggDownFFAimed")) return "Calm";
			if (type == Type::kFrenzy || type == Type::kDemoralize || art("InfluenceAggUpFFAimed")) return "Frenzy";
			return "Illusion";

		case AV::kConjuration:
			if (kw("MagicSummonWind") || kw("MagicSummonWater")) return "ConjureWater";
			if (kw("MagicDamageEarth")) return "ConjureEarth";
			if (has("MagicSummonFire") || kw("WB_Conjuration_Detonate") || has("DLC2MagicAshSpawn")) return "ConjureFire";
			if (has("MagicSummonFrost")) return "ConjureFrost";
			if (has("MagicSummonShock")) return "ConjureShock";
			if (has("MagicSummonFamiliar")) return "ConjureFamiliar";
			if (type == Type::kReanimate || has("MagicSummonUndead")) return "Reanimate";
			if (type == Type::kBanish || Contains(name, "Banish")) return "Banish";
			if (type == Type::kBoundWeapon || type == Type::kCommandSummoned || kw("MAG_MagicInfluenceCommand") || kw("WB_Conjuration_ControlBuff")) return "BoundWeapon";
			if (type == Type::kSoulTrap || art("SoulTrapFFActor")) return "SoulTrap";
			if (has("MagicRestoreHealth")) return "Heal";
			return "Conjure";

		default:
			return nullptr;
		}
	}

	bool IsHandRune(RE::SpellItem* a_spell, int a_hand)
	{
		auto* keyword = handKeywords[a_hand];
		if (!keyword) {
			return false;
		}
		for (const auto* effect : a_spell->effects) {
			if (effect && effect->baseEffect && effect->baseEffect->HasKeyword(keyword)) {
				return true;
			}
		}
		return false;
	}

	void RemoveRune(RE::SpellItem* a_rune, const char* a_why)
	{
		if (a_rune && Player()->HasSpell(a_rune)) {
			if (Debug::log) {
				Debug::Line(Player(), std::format("remove '{}' ({}), it was: {}", a_rune->GetName(), a_why, Runes::EffectState(Player(), a_rune)));
			}
			Player()->RemoveSpell(a_rune);
		}
	}

	void RemoveHandRunes(int a_hand, const char* a_why, RE::SpellItem* a_keep = nullptr)
	{
		std::vector<RE::SpellItem*> found;
		for (auto* spell : Player()->GetActorRuntimeData().addedSpells) {
			if (spell && spell != a_keep && IsHandRune(spell, a_hand)) {
				found.push_back(spell);
			}
		}
		for (auto* rune : found) {
			RemoveRune(rune, a_why);
		}
	}

	// After a moment, so the sheathe animation can progress. A rune cast meanwhile on this hand stays,
	// anything older goes
	void RemoveLater(int a_hand, const char* a_why)
	{
		Later(100, [a_hand, a_why] { RemoveHandRunes(a_hand, a_why, hands[a_hand].rune); });
	}

	void Cast(int a_hand, bool a_weaponDraw)
	{
		auto*       player = Player();
		auto*       object = player->GetEquippedObject(a_hand == kLeft);
		const char* hand = kHandName[a_hand];

		auto* spell = object && object->Is(RE::FormType::Spell) ? object->As<RE::SpellItem>() : nullptr;
		auto* scroll = object && object->Is(RE::FormType::Scroll) ? object->As<RE::ScrollItem>() : nullptr;
		RE::MagicItem* item = spell ? static_cast<RE::MagicItem*>(spell) : static_cast<RE::MagicItem*>(scroll);
		if (!item) {
			Debug::Line(player, std::format("{} hand: no spell or scroll", hand));
			return;
		}

		bool ritual = false;
		if (spell) {
			auto* master = Get<RE::BGSKeyword>("RitualSpellEffect");
			auto* illusion = Get<RE::BGSKeyword>("RitualSpellIllusion");
			ritual = On("po3_RUNE_MasterSpellsToggle") && ((master && spell->HasKeyword(master)) || (illusion && spell->HasKeyword(illusion)));
		}
		if (ritual && a_hand == kRight) {
			return;  // one ritual rune, from the left hand
		}

		auto* effect = Costliest(item);
		if (!effect) {
			return;
		}
		if (spell && !ritual) {
			const auto casting = effect->data.castingType;
			const auto delivery = effect->data.delivery;
			const bool allowed = (casting == RE::MagicSystem::CastingType::kFireAndForget && On("po3_RUNE_FFSpellsTogglePC")) ||
			                     (casting == RE::MagicSystem::CastingType::kConcentration && On("po3_RUNE_ConcSpellsTogglePC")) ||
			                     (delivery == RE::MagicSystem::Delivery::kSelf && On("po3_RUNE_SelfSpellsTogglePC")) ||
			                     DualCasting();
			if (!allowed) {
				if (Debug::log || Debug::notify) {
					Debug::Result(player, std::format("{} '{}' [{:08X}] skipped: cast type {} / delivery {} is off in the MCM", hand,
						item->GetName(), item->GetFormID(), static_cast<int>(casting), static_cast<int>(delivery)));
				}
				return;
			}
		}
		if (scroll && !On("po3_RUNE_ScrollsToggle")) {
			Debug::Line(player, std::format("{} '{}': scroll runes are off in the MCM", hand, item->GetName()));
			return;
		}

		const char* name = RuneName(item, effect);
		if (!name) {
			if (Debug::log || Debug::notify) {
				Debug::Result(player, std::format("{} '{}' [{:08X}] skipped: no rune for this magic school (skill id {})", hand,
					item->GetName(), item->GetFormID(), static_cast<int>(effect->data.associatedSkill)));
			}
			return;
		}

		const bool ward = std::string_view(name) == "Ward"sv;
		if (ward && ritual) {
			return;
		}
		if (ward && a_weaponDraw) {
			Debug::Line(player, std::format("{} '{}': ward, waits for the cast", hand, item->GetName()));
			return;  // would light up the ward on draw
		}

		auto*             rune = Get<RE::SpellItem>(ward ? std::string("po3_RUNE_WardFX") :
														  std::string("po3_RUNE_") + name + (ritual ? "Ritual" : a_hand == kLeft ? "Left" : "Right"));
		auto&             state = hands[a_hand];
		if (!rune) {
			if (Debug::log || Debug::notify) {
				Debug::Result(player, std::format("{} '{}': the mod has no {}rune for '{}'", hand, item->GetName(), ritual ? "ritual " : "", name));
			}
			return;
		}

		state.source = object;
		state.scroll = scroll != nullptr;
		state.rune = rune;
		state.ward = ward;
		++state.casts;

		if (!player->HasSpell(rune)) {
			const bool added = player->AddSpell(rune);
			if (Debug::log || Debug::notify) {
				Debug::Result(player, std::format("{} '{}' [{:08X}] -> {}rune '{}' {}", hand, item->GetName(), item->GetFormID(),
					ritual ? "ritual " : "", name, added && player->HasSpell(rune) ? "added" : "FAILED to add"));
			}
		} else if (Debug::log) {
			Debug::Line(player, std::format("{} '{}': rune '{}' already there, {}", hand, item->GetName(), name, Runes::EffectState(player, rune)));
		}
	}

	// Settings the MCM keeps in its own script variables
	float MenuFloat(const RE::BSTSmartPointer<RE::BSScript::Object>& a_menu, const char* a_name, float a_fallback)
	{
		const auto* variable = a_menu ? a_menu->GetVariable(a_name) : nullptr;
		return variable && variable->IsFloat() ? variable->GetFloat() : a_fallback;
	}

	RE::BSTSmartPointer<RE::BSScript::Object> Menu()
	{
		RE::BSTSmartPointer<RE::BSScript::Object> object;
		auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		auto* data = RE::TESDataHandler::GetSingleton();
		auto* quest = data->LookupForm<RE::TESQuest>(0x068859, "StrangeRunes.esp");
		if (vm && quest) {
			const auto handle = vm->GetObjectHandlePolicy()->GetHandleForObject(quest->GetFormType(), quest);
			vm->FindBoundObject(handle, "PO3_RUNEMCMenu", object);
		}
		return object;
	}

	// Move and scale the left rune to sit between the hands (what Papyrus Extender's UpdateHitEffectArtNode does;
	// adapted from powerofthree's PapyrusExtenderSSE, MIT)
	bool PlaceDualRune(RE::SpellItem* a_rune)
	{
		const auto* first = a_rune->effects.empty() ? nullptr : a_rune->effects[0];
		auto*       art = first && first->baseEffect ? first->baseEffect->data.hitEffectArt : nullptr;
		auto*       processLists = RE::ProcessLists::GetSingleton();
		if (!art || !processLists) {
			return false;
		}

		const auto                handle = Player()->CreateRefHandle();
		RE::ModelReferenceEffect* found = nullptr;
#ifdef SR_LEGACY_COMMONLIB
		processLists->ForEachModelEffect([&](RE::ModelReferenceEffect& a_ref) {
			auto* a_effect = &a_ref;
#else
		processLists->ForEachModelEffect([&](RE::ModelReferenceEffect* a_effect) {
#endif
			if (a_effect->target == handle && a_effect->artObject == art) {
				found = a_effect;
				return RE::BSContainer::ForEachResult::kStop;
			}
			return RE::BSContainer::ForEachResult::kContinue;
		});
		auto attached = found ? found->hitEffectArtData.attachedArt : nullptr;
		if (!attached) {
			return false;
		}

		const auto        menu = Menu();
		std::string       node = "MagicEffectsNode";
		if (const auto* variable = menu ? menu->GetVariable("dNodeName") : nullptr; variable && variable->IsString()) {
			node = variable->GetString();
		}
		constexpr float kRadians = 3.14159265f / 180.0f;
		RE::NiTransform transform;
		transform.translate = { MenuFloat(menu, "dTranslateX", 0.0f), MenuFloat(menu, "dTranslateY", 64.0f), MenuFloat(menu, "dTranslateZ", 24.0f) };
		transform.rotate.SetEulerAnglesXYZ(RE::NiPoint3{ MenuFloat(menu, "dRotateX", -180.0f) * kRadians,
			MenuFloat(menu, "dRotateY", 0.0f) * kRadians, MenuFloat(menu, "dRotateZ", 0.0f) * kRadians });
		transform.scale = MenuFloat(menu, "dScale", 3.1f);

		const RE::BSFixedString toNode(node);
		if (!node.empty() && found->hitEffectArtData.nodeName != toNode) {
			auto* root = found->hitEffectArtData.current3DRoot.get();
			auto* object = root ? root->GetObjectByName(toNode) : nullptr;
			auto* newNode = object ? object->AsNode() : nullptr;
			if (newNode) {
				if (auto* attachTo = attached->GetExtraData<RE::NiStringsExtraData>("AttachT"); attachTo && attachTo->size > 0 && attachTo->value[0]) {
					const auto named = "NamedNode&" + node;
					RE::free(attachTo->value[0]);
					attachTo->value[0] = RE::calloc<char>(named.size() + 1);
					std::memcpy(attachTo->value[0], named.c_str(), named.size());
				}
				newNode->AttachChild(attached.get(), true);
				found->hitEffectArtData.nodeName = toNode;
			}
		}
#ifdef SR_LEGACY_COMMONLIB
		for (auto& child : attached->GetChildren()) {
#else
		for (auto& child : attached->children) {
#endif
			if (child) {
				child->local = transform;
			}
		}
		return true;
	}

	// The rune art appears a few frames after the spell is added
	void PlaceDualRuneLater(RE::SpellItem* a_rune, int a_tries)
	{
		Later(a_tries == 0 ? 200 : 100, [a_rune, a_tries] {
			if (hands[kLeft].rune != a_rune) {
				return;
			}
			if (PlaceDualRune(a_rune)) {
				Debug::Line(Player(), "dual cast rune placed");
			} else if (a_tries < 10) {
				PlaceDualRuneLater(a_rune, a_tries + 1);
			} else {
				Debug::Result(Player(), "dual cast rune: its art never appeared, not moved");
			}
		});
	}

	void CastDual()
	{
		Cast(kLeft, false);
		currentlyDual = true;
		if (hands[kLeft].rune) {
			PlaceDualRuneLater(hands[kLeft].rune, 0);
		}
		RemoveRune(hands[kRight].rune, "dual casting");
		hands[kRight].rune = nullptr;
	}

	void SpellFired(int a_hand, bool a_castOnEquip)
	{
		auto& state = hands[a_hand];
		if (!state.source || !state.rune) {
			return;
		}
		if (!state.scroll) {
			if (a_castOnEquip) {
				return;
			}
			const auto* effect = Costliest(state.source->As<RE::SpellItem>());
			if (!effect || effect->data.castingType != RE::MagicSystem::CastingType::kFireAndForget) {
				return;
			}
		}
		Later(state.scroll ? 0 : 100, [a_hand, rune = state.rune, casts = state.casts] {
			if (hands[a_hand].casts == casts) {
				RemoveRune(rune, "spell fired");
				hands[a_hand].rune = nullptr;
			}
		});
	}

	void ClearState()
	{
		for (auto& hand : hands) {
			const auto casts = hand.casts;
			hand = Hand{};
			hand.casts = casts;
		}
		currentlyDual = false;
	}
}

namespace PlayerRunes
{
	bool Load()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		ability = data->LookupForm<RE::SpellItem>(0x03AEDF, "StrangeRunes.esp");
		handKeywords[kLeft] = data->LookupForm<RE::BGSKeyword>(0x202C7A, "StrangeRunes.esp");
		handKeywords[kRight] = data->LookupForm<RE::BGSKeyword>(0x202C79, "StrangeRunes.esp");
		if (!ability || !handKeywords[kLeft] || !handKeywords[kRight]) {
			SKSE::log::warn("player ability or hand keywords missing; player runes are off");
			ability = nullptr;
			return false;
		}
		return true;
	}

	void OnAnimEvent(Runes::Event a_event)
	{
		using E = Runes::Event;
		if (!Enabled()) {
			return;
		}
		const bool castOnEquip = On("po3_RUNE_CastOnEquipTogglePC");
		const bool dual = DualCasting();

		if (Debug::log) {
			constexpr const char* kNames[] = { "weapon draw", "begin cast left", "begin cast right", "spell fired left", "spell fired right", "cast stop", "weapon sheathe" };
			Debug::Line(Player(), std::format("event: {}{}", kNames[static_cast<int>(a_event)], dual ? " (dual)" : ""));
		}

		switch (a_event) {
		case E::kWeaponDraw:
			if (castOnEquip) {
				Cast(kLeft, true);
				Cast(kRight, true);
			}
			break;
		case E::kBeginCastLeft:
			if (dual && !currentlyDual) {
				CastDual();
			} else if (!castOnEquip || !hands[kLeft].rune) {
				Cast(kLeft, false);
			}
			break;
		case E::kBeginCastRight:
			if (dual && !currentlyDual) {
				if (!hands[kLeft].rune) {
					CastDual();
				}
				RemoveRune(hands[kRight].rune, "dual casting");
				hands[kRight].rune = nullptr;
			} else if (!castOnEquip || !hands[kRight].rune) {
				Cast(kRight, false);
			}
			break;
		case E::kSpellFireRight:
			SpellFired(kRight, castOnEquip);
			break;
		case E::kSpellFireLeft:
			if (dual && !currentlyDual) {
				CastDual();
			}
			SpellFired(kLeft, castOnEquip);
			break;
		case E::kCastStop:
			if (currentlyDual && !dual) {
				RemoveRune(hands[kLeft].rune, "dual cast ended");
				hands[kLeft].rune = nullptr;
				currentlyDual = false;
			}
			for (auto& hand : hands) {
				if (hand.ward) {
					RemoveRune(hand.rune, "ward cast stopped");
					hand.rune = nullptr;
					hand.ward = false;
				}
			}
			if (!castOnEquip) {
				auto*      values = Player()->AsActorValueOwner();
				const auto max = values->GetPermanentActorValue(AV::kMagicka);
				if (max > 0.0f && values->GetActorValue(AV::kMagicka) / max <= 0.01f) {
					ClearState();
					RemoveLater(kLeft, "out of magicka");
					RemoveLater(kRight, "out of magicka");
				}
			}
			break;
		case E::kWeaponSheathe:
			if (hands[kLeft].rune || hands[kRight].rune) {
				ClearState();
				RemoveLater(kLeft, "weapon sheathed");
				RemoveLater(kRight, "weapon sheathed");
			}
			break;
		}
	}

	void OnEquip(RE::TESForm* a_object, bool a_equipped)
	{
		if (!Enabled() || !a_object || !(a_object->Is(RE::FormType::Spell) || a_object->Is(RE::FormType::Scroll))) {
			return;
		}
		if (const auto* spell = a_object->As<RE::SpellItem>(); spell && a_object->Is(RE::FormType::Spell) &&
			spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) {
			return;  // abilities (the runes themselves) are not hand spells
		}

		if (a_equipped) {
			if (On("po3_RUNE_CastOnEquipTogglePC") && GraphBool("IsEquipping")) {
				if (Player()->GetEquippedObject(true) == a_object) {
					Cast(kLeft, false);
				} else if (Player()->GetEquippedObject(false) == a_object) {
					Cast(kRight, false);
				}
			}
			return;
		}

		for (const int side : { kLeft, kRight }) {
			auto& hand = hands[side];
			if (hand.source == a_object && Player()->GetEquippedObject(side == kLeft) != a_object) {
				const auto casts = hand.casts;
				hand = Hand{};
				hand.casts = casts;
				RemoveLater(side, "spell unequipped");
			}
		}
	}

	void Forget()
	{
		++generation;
		ClearState();
	}

	void AfterLoad()
	{
		if (!Enabled()) {
			return;
		}
		RemoveHandRunes(kLeft, "leftover in save");
		RemoveHandRunes(kRight, "leftover in save");
		RemoveRune(Get<RE::SpellItem>("po3_RUNE_WardFX"), "leftover in save");
		if (On("po3_RUNE_CastOnEquipTogglePC") && Player()->AsActorState()->IsWeaponDrawn()) {
			Later(1000, [] {
				Cast(kLeft, true);
				Cast(kRight, true);
			});
		}
	}
}
