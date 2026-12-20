[ComponentEditorProps(category: "R3D/Weapons", description: "Puts the launchers on a rack with more than eight weapon slots where the server has them")]
class R3D_RackSlotSyncComponentClass : ScriptComponentClass
{
}

//! Arma Reforger puts a replicated launcher of the rack's 9th slot or a later one into the 8th on a joining client. The
//! launchers of those slots push each other out: the client's pods hang in the wrong place or not on the aircraft at
//! all, and it weighs the aircraft without them.
//!
//! The server sends which launcher is in which slot; a client that has it differently puts it there. It goes on the
//! aircraft, not on the rack.
class R3D_RackSlotSyncComponent : ScriptComponent
{
	protected static const int INTERVAL = 1000;	// ms
	protected static const int MAX_TRIES = 5;		// for one state of the server's racks

	//! rack, slot number and launcher of every slot on the racks (rack and launcher as RplId, 0 for none)
	[RplProp(onRplName: "OnLaunchersChanged")]
	protected ref array<int> m_aLaunchers = {};

	protected int m_iWrongBefore;	// what was wrong at the last check (0: nothing)
	protected int m_iKnownBefore;	// launchers of the server's that were streamed in then
	protected int m_iTries;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		// a timer, not frame events: a client gets none for an aircraft it only looks at
		if (GetGame().InPlayMode())
			GetGame().GetCallqueue().CallLater(Check, INTERVAL, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		IEntity owner = GetOwner();
		if (!owner)
			return;
		if (Replication.IsServer())
			Send(owner);
		else if (!m_aLaunchers.IsEmpty())
			Repair(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLaunchersChanged()
	{
		m_iWrongBefore = 0;
		m_iTries = 0;
	}

	//------------------------------------------------------------------------------------------------
	//! The weapon slots of the racks on the aircraft, not those of the people in it
	protected void FindSlots(IEntity parent, notnull array<WeaponSlotComponent> slots)
	{
		IEntity child = parent.GetChildren();
		while (child)
		{
			if (Turret.Cast(child))
			{
				array<Managed> found = {};
				child.FindComponents(WeaponSlotComponent, found);
				foreach (Managed m : found)
					slots.Insert(WeaponSlotComponent.Cast(m));
			}
			child = child.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void Send(IEntity owner)
	{
		array<WeaponSlotComponent> slots = {};
		FindSlots(owner, slots);
		array<int> now = {};
		foreach (WeaponSlotComponent slot : slots)
		{
			now.Insert(IdOf(slot.GetOwner()));
			now.Insert(slot.GetWeaponSlotIndex());
			now.Insert(IdOf(slot.GetWeaponEntity()));
		}
		bool same = now.Count() == m_aLaunchers.Count();
		for (int i = 0; same && i < now.Count(); i++)
			same = now[i] == m_aLaunchers[i];
		if (same)
			return;
		m_aLaunchers = now;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	protected static int IdOf(IEntity e)
	{
		if (!e)
			return 0;
		RplComponent rpl = RplComponent.Cast(e.FindComponent(RplComponent));
		if (!rpl)
			return 0;
		return rpl.Id();
	}

	//------------------------------------------------------------------------------------------------
	//! True when the launcher really hangs in this slot: a slot can name a launcher that sits in another one
	protected static bool IsIn(notnull IEntity launcher, notnull WeaponSlotComponent slot)
	{
		if (slot.GetWeaponEntity() != launcher)
			return false;
		InventoryItemComponent item = InventoryItemComponent.Cast(launcher.FindComponent(InventoryItemComponent));
		if (item)
			return item.GetParentSlot() == slot.GetSlotInfo();
		return launcher.GetParent() == slot.GetOwner();
	}

	//------------------------------------------------------------------------------------------------
	protected void Repair(IEntity owner)
	{
		array<WeaponSlotComponent> slots = {};
		FindSlots(owner, slots);
		array<WeaponSlotComponent> listed = {};	// slots whose server state is known here
		array<IEntity> launchers = {};			// what the server has in them, null for nothing
		array<bool> redo = {};
		int wrong;	// which slots, as one number
		int known;
		for (int i = 0; i + 2 < m_aLaunchers.Count(); i += 3)
		{
			IEntity launcher;
			if (m_aLaunchers[i + 2] != 0)
			{
				RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_aLaunchers[i + 2]));
				if (!rpl || !rpl.GetEntity())
					continue;	// not streamed in yet
				launcher = rpl.GetEntity();
				known++;
			}
			foreach (WeaponSlotComponent slot : slots)
			{
				if (slot.GetWeaponSlotIndex() != m_aLaunchers[i + 1] || IdOf(slot.GetOwner()) != m_aLaunchers[i])
					continue;
				bool bad;
				if (launcher)
					bad = !IsIn(launcher, slot);
				else
					bad = IdOf(slot.GetWeaponEntity()) != 0;	// empty on the server
				listed.Insert(slot);
				launchers.Insert(launcher);
				redo.Insert(bad);
				if (bad)
					wrong = wrong * 31 + i + 1;
				break;
			}
		}
		if (known != m_iKnownBefore)
			m_iTries = 0;	// another launcher has arrived
		m_iKnownBefore = known;
		// act only when the same slots were wrong at the last check: not on a change still on its way here
		bool again = wrong != 0 && wrong == m_iWrongBefore;
		m_iWrongBefore = wrong;
		if (!again || m_iTries >= MAX_TRIES)
			return;
		m_iTries++;
		// a slot that is right, but whose launcher a wrong slot names too, would lose it when that one is emptied
		foreach (int n, WeaponSlotComponent slot : listed)
		{
			if (redo[n] || !launchers[n])
				continue;
			foreach (int k, WeaponSlotComponent other : listed)
			{
				if (k != n && redo[k] && other.GetWeaponEntity() == launchers[n])
					redo[n] = true;
			}
		}
		// empty them all first: a launcher that still hangs in another of them would be pushed out again
		foreach (int n, WeaponSlotComponent slot : listed)
		{
			if (redo[n])
				slot.SetWeapon(null);
		}
		foreach (int n, WeaponSlotComponent slot : listed)
		{
			if (!redo[n] || !launchers[n])
				continue;
			slot.SetWeapon(launchers[n]);
			if (!IsIn(launchers[n], slot))
				Print(string.Format("R3D_RackSlotSyncComponent: could not put %1 back in slot %2 (try %3)", launchers[n], slot.GetWeaponSlotIndex(), m_iTries), LogLevel.WARNING);
		}
	}
}
