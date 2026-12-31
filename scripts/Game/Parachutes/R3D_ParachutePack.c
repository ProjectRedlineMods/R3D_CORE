//! The parachute has its own place on the character (Character_Base), so whoever wears one keeps their backpack
class R3D_LoadoutParachuteArea : LoadoutAreaType
{
}

[ComponentEditorProps(category: "R3D/Parachutes", description: "On a parachute pack that is worn in the character's parachute slot")]
class R3D_ParachutePackComponentClass : ScriptComponentClass {}

//! A parachute that is put on before the flight: an item for the character's own parachute slot, taken from an arsenal, a
//! crate, the ground or the aircraft (R3D_ParachutePackAction). A jumper without one is given one as they jump
//! (GiveTo). Its canopy is the one that opens. Once that is open the canopy draws the harness with the empty pack, and
//! after the landing the used pack is gone. The wearer's own backpack hangs in front meanwhile (R3D_FrontRucksack).
class R3D_ParachutePackComponent : ScriptComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "The canopy in it", "et")]
	protected ResourceName m_sCanopy;

	[Attribute("", UIWidgets.ResourceNamePicker, "Straps the wearer's own backpack hangs on, in front", "xob")]
	protected ResourceName m_sStraps;

	[Attribute("", UIWidgets.ResourceNamePicker, "The case a backpack radio is carried in meanwhile", "xob")]
	protected ResourceName m_sRadioCase;

	[Attribute("0 -0.09 0.19", UIWidgets.EditBox, "Standing: where the upper edge of the backpack hangs, from the hips, m")]
	protected vector m_vRucksackTop;

	[Attribute("0 -0.01 0.28", UIWidgets.EditBox, "Sitting: where the lower edge of the backpack stands on the knees, close against the reserve, from the hips, m")]
	protected vector m_vRucksackLap;

	protected ref R3D_FrontRucksack m_Rucksack = new R3D_FrontRucksack();
	protected bool m_bHidden;

	static R3D_ParachutePackComponent WornBy(IEntity character)
	{
		if (!character)
			return null;
		EquipedLoadoutStorageComponent loadout = EquipedLoadoutStorageComponent.Cast(character.FindComponent(EquipedLoadoutStorageComponent));
		if (!loadout)
			return null;
		IEntity pack = loadout.GetClothFromArea(R3D_LoadoutParachuteArea);
		if (!pack)
			return null;
		return R3D_ParachutePackComponent.Cast(pack.FindComponent(R3D_ParachutePackComponent));
	}

	ResourceName GetCanopy()
	{
		return m_sCanopy;
	}

	//! Server: puts a parachute on somebody who wears none. False when they have no place for one.
	static bool GiveTo(IEntity character, ResourceName prefab)
	{
		if (!Replication.IsServer() || !character || prefab.IsEmpty() || WornBy(character))
			return false;
		EquipedLoadoutStorageComponent loadout = EquipedLoadoutStorageComponent.Cast(character.FindComponent(EquipedLoadoutStorageComponent));
		InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		if (!loadout || !manager)
			return false;
		LoadoutSlotInfo slot = loadout.GetSlotFromArea(R3D_LoadoutParachuteArea);
		return slot && manager.TrySpawnPrefabToStorage(prefab, loadout, slot.GetID());
	}

	//! Server: this parachute is gone, worn, carried in a bag or lying around
	static bool Remove(notnull IEntity pack)
	{
		if (!Replication.IsServer())
			return false;
		InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(pack.GetRootParent().FindComponent(InventoryStorageManagerComponent));
		if (manager && manager.TryDeleteItem(pack))
			return true;
		InventoryItemComponent item = InventoryItemComponent.Cast(pack.FindComponent(InventoryItemComponent));
		if (item && item.GetParentSlot())
			return false;	// tried again
		SCR_EntityHelper.DeleteEntityAndChildren(pack);
		return true;
	}

	//! Server: takes the worn parachute away (handed back)
	static bool TakeFrom(IEntity character)
	{
		R3D_ParachutePackComponent pack = WornBy(character);
		if (!Replication.IsServer() || !pack)
			return false;
		InventoryStorageManagerComponent manager = InventoryStorageManagerComponent.Cast(character.FindComponent(InventoryStorageManagerComponent));
		return manager && manager.TryDeleteItem(pack.GetOwner());
	}

	override void OnPostInit(IEntity owner)
	{
		if (!System.IsConsoleApp())
			SetEventMask(owner, EntityEvent.FRAME);
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		ChimeraCharacter wearer = ChimeraCharacter.Cast(owner.GetParent());
		if (!wearer || WornBy(wearer) != this)
		{
			m_Rucksack.PutBack();
			Hide(false);
			return;
		}
		// under the canopy: that draws the opened harness and hangs the backpack below it
		ZEL_ParachuteComponent canopy = ZEL_ParachuteComponent.CanopyOf(wearer);
		if (canopy)
		{
			m_Rucksack.PutBack();
			Hide(canopy.IsHarnessShown());
			return;
		}
		Hide(false);
		m_Rucksack.SetRadioCase(m_sRadioCase);
		vector hips[4];
		Animation anim = wearer.GetAnimation();
		int bone = -1;
		if (anim)
			bone = anim.GetBoneIndex("Hips");
		if (bone == -1)
			return;
		anim.GetBoneMatrix(bone, hips);
		if (wearer.IsInVehicle())
		{
			// the hips tilt back in a seat, the backpack stands upright
			vector lap[4];
			Math3D.MatrixIdentity4(lap);
			lap[3] = hips[3];
			m_Rucksack.ShowAt(wearer, wearer, lap, m_vRucksackLap, true, ResourceName.Empty);
		}
		else
			m_Rucksack.ShowAt(wearer, wearer, hips, m_vRucksackTop, false, m_sStraps);
	}

	protected void Hide(bool hide)
	{
		if (hide)
		{
			if (GetOwner().GetFlags() & EntityFlags.VISIBLE)
				GetOwner().ClearFlags(EntityFlags.VISIBLE, true);
		}
		else if (m_bHidden)
			GetOwner().SetFlags(EntityFlags.VISIBLE, true);
		m_bHidden = hide;
	}

	override void OnDelete(IEntity owner)
	{
		m_Rucksack.PutBack();
		super.OnDelete(owner);
	}
}

//------------------------------------------------------------------------------------------------
//! At an aircraft with paratroop exits, outside and in the seats: put on a parachute, or hand it back
class R3D_ParachutePackAction : ScriptedUserAction
{
	protected R3D_ParatroopDropComponent m_Drop;
	protected ResourceName m_sCanopy;	// whose pack was looked up last
	protected ResourceName m_sPack;

	//! What somebody gets here ("": there is none for them)
	protected ResourceName PackFor(IEntity user)
	{
		ResourceName canopy = m_Drop.CanopyFor(user);
		if (canopy != m_sCanopy)
		{
			m_sCanopy = canopy;
			m_sPack = ZEL_ParachuteComponent.PackOf(canopy);
		}
		return m_sPack;
	}

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Drop = R3D_ParatroopDropComponent.Cast(pOwnerEntity.FindComponent(R3D_ParatroopDropComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!m_Drop)
			return false;
		EquipedLoadoutStorageComponent loadout = EquipedLoadoutStorageComponent.Cast(user.FindComponent(EquipedLoadoutStorageComponent));
		if (!loadout || !loadout.GetSlotFromArea(R3D_LoadoutParachuteArea))
			return false;
		return R3D_ParachutePackComponent.WornBy(user) || !PackFor(user).IsEmpty();
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_PutOnParachute";
		if (R3D_ParachutePackComponent.WornBy(SCR_PlayerController.GetLocalControlledEntity()))
			outName = "#R3D-UI_HandBackParachute";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Drop)
			return;
		if (R3D_ParachutePackComponent.WornBy(pUserEntity))
			R3D_ParachutePackComponent.TakeFrom(pUserEntity);
		else
			R3D_ParachutePackComponent.GiveTo(pUserEntity, PackFor(pUserEntity));
	}
}
