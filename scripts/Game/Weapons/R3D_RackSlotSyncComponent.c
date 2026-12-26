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
	protected static const int INTERVAL = 1000;	// ms, server
	protected static const int CLIENT_INTERVAL = 250;	// ms: a pod in the wrong slot shows for two checks before it is moved
	protected static const int MAX_TRIES = 20;		// for one state of the server's racks (5 s on a client)

	//! rack, slot number and launcher of every slot on the racks (rack and launcher as RplId, 0 for none)
	[RplProp(onRplName: "OnLaunchersChanged")]
	protected ref array<int> m_aLaunchers = {};

	protected int m_iWrongBefore;	// what was wrong at the last check (0: nothing)
	protected int m_iKnownBefore;	// launchers of the server's that were streamed in then
	protected int m_iTries;
	protected static const int SLOTS_KEPT = 10;		// checks
	protected static const int QUIET_CHECKS = 20;	// checks from one look to the next when nothing is wrong (client, 5 s)
	protected ref array<WeaponSlotComponent> m_aSlots;
	protected int m_iSlotsFor;
	protected ref array<int> m_aNow = {};
	protected int m_iQuiet;

	//! Launchers on the server's list, times three
	protected int CountListed()
	{
		int n;
		for (int i = 2; i < m_aLaunchers.Count(); i += 3)
		{
			if (m_aLaunchers[i] != 0)
				n += 3;
		}
		return n;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		// a timer, not frame events: a client gets none for an aircraft it only looks at
		if (!GetGame().InPlayMode())
			return;
		int interval = INTERVAL;
		if (!Replication.IsServer())
			interval = CLIENT_INTERVAL;
		GetGame().GetCallqueue().CallLater(Check, interval, true);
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
		else if (!m_aLaunchers.IsEmpty() && (m_iWrongBefore != 0 || --m_iQuiet <= 0))
		{
			// everything where it belongs: less often, until the server sends something else
			Repair(owner);
			m_iQuiet = 1;
			if (m_iWrongBefore == 0 && m_iKnownBefore * 3 >= CountListed())
				m_iQuiet = QUIET_CHECKS;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnLaunchersChanged()
	{
		m_iWrongBefore = 0;
		m_iTries = 0;
		m_iQuiet = 0;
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
		// looked for again now and then only: racks do not come and go
		if (!m_aSlots || m_iSlotsFor <= 0)
		{
			m_aSlots = {};
			FindSlots(owner, m_aSlots);
			m_iSlotsFor = SLOTS_KEPT;
		}
		m_iSlotsFor--;
		array<WeaponSlotComponent> slots = m_aSlots;
		array<int> now = m_aNow;
		now.Clear();
		foreach (WeaponSlotComponent slot : slots)
		{
			if (!slot)
				continue;
			now.Insert(IdOf(slot.GetOwner()));
			now.Insert(slot.GetWeaponSlotIndex());
			now.Insert(IdOf(slot.GetWeaponEntity()));
		}
		bool same = now.Count() == m_aLaunchers.Count();
		for (int i = 0; same && i < now.Count(); i++)
			same = now[i] == m_aLaunchers[i];
		if (same)
			return;
		m_aLaunchers.Copy(now);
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
