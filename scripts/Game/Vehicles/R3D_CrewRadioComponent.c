// Arma Reforger (Enfusion engine). Crew radio: intercom + long-range radio, issued while seated.
// Server side: every 0.5 s the aircraft's seats are scanned. A character in a listed seat gets the matching radio
// items put into its inventory, and they are deleted again when it leaves or changes seat, dies, or the aircraft is
// destroyed or deleted. Carried radios are what the vanilla voice system (VoN) both transmits and receives on, so this
// works exactly like a backpack radio:
// - Long-range radio (a backpack type radio item of the aircraft mod): pilots, for air-ground traffic.
//   Channel 1 starts on the crew faction's platoon net.
// - Intercom (a personal type radio item of short range): the crew.
//   Each live aircraft holds its own intercom channel (100-200 MHz band, above the vanilla man radios), so two aircraft
//   never share one.
// Both radios carry the crew faction's encryption key: VoN refuses to transmit on a radio with another key when
// cross-faction radio is off (SCR_VONController).
[ComponentEditorProps(category: "R3D/Aircraft", description: "Issues intercom and long-range radio items to the seated crew")]
class R3D_CrewRadioComponentClass : ScriptComponentClass
{
}

//! What one seated character currently holds
class R3D_CrewRadioIssue
{
	string m_sSeat;
	IEntity m_Intercom;
	IEntity m_LongRange;
	float m_fRetryAt;
}

class R3D_CrewRadioComponent : ScriptComponent
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Long-range radio item", "et")]
	protected ResourceName m_sLongRangeRadio;

	[Attribute("", UIWidgets.ResourceNamePicker, "Intercom item", "et")]
	protected ResourceName m_sIntercom;

	[Attribute("", desc: "Seat names (compartment unique names) that get the long-range radio, space separated")]
	protected string m_sLongRangeSeats;

	[Attribute("", desc: "Seat names that get the intercom, space separated")]
	protected string m_sIntercomSeats;

	static const int CHECK_MS = 500;
	static const float RETRY_MS = 10000;
	static const int INTERCOM_MIN_KHZ = 100000;
	static const int INTERCOM_STEP_KHZ = 25;
	static const int INTERCOM_CHANNELS = 4000;	// 100.000 - 199.975 MHz

	//! Intercom channel -> aircraft holding it (server)
	protected static ref map<int, R3D_CrewRadioComponent> s_mIntercomChannels = new map<int, R3D_CrewRadioComponent>();

	protected int m_iIntercomChannel = -1;
	protected ref array<string> m_aLongRangeSeats = {};
	protected ref array<string> m_aIntercomSeats = {};
	protected ref map<IEntity, ref R3D_CrewRadioIssue> m_mIssued = new map<IEntity, ref R3D_CrewRadioIssue>();

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;
		m_sLongRangeSeats.Split(" ", m_aLongRangeSeats, true);
		m_sIntercomSeats.Split(" ", m_aIntercomSeats, true);
		for (int c = 0; c < INTERCOM_CHANNELS; c++)
		{
			R3D_CrewRadioComponent holder = s_mIntercomChannels.Get(c);
			if (!holder)
			{
				s_mIntercomChannels.Set(c, this);
				m_iIntercomChannel = c;
				break;
			}
		}
		GetGame().GetCallqueue().CallLater(Check, CHECK_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
		foreach (IEntity character, R3D_CrewRadioIssue issue : m_mIssued)
			TakeBack(character, issue);
		m_mIssued.Clear();
		if (m_iIntercomChannel >= 0 && s_mIntercomChannels.Get(m_iIntercomChannel) == this)
			s_mIntercomChannels.Remove(m_iIntercomChannel);
	}

	//------------------------------------------------------------------------------------------------
	//! This aircraft's intercom frequency (kHz), or 0 when every channel is taken
	int GetIntercomFrequency()
	{
		if (m_iIntercomChannel < 0)
			return 0;
		return INTERCOM_MIN_KHZ + m_iIntercomChannel * INTERCOM_STEP_KHZ;
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsAircraftDestroyed()
	{
		DamageManagerComponent dm = DamageManagerComponent.Cast(GetOwner().FindComponent(DamageManagerComponent));
		return dm && dm.IsDestroyed();
	}

	//------------------------------------------------------------------------------------------------
	protected void Check()
	{
		// who sits where now (nobody counts once the aircraft is destroyed)
		map<IEntity, string> seated = new map<IEntity, string>();
		if (!IsAircraftDestroyed())
		{
			CollectSeats(GetOwner(), seated);
			IEntity part = GetOwner().GetChildren();
			while (part)
			{
				CollectSeats(part, seated);
				part = part.GetSibling();
			}
		}

		// take everything back from characters who left
		array<IEntity> gone = {};
		foreach (IEntity character, R3D_CrewRadioIssue issue : m_mIssued)
		{
			if (!character || !seated.Contains(character))
			{
				TakeBack(character, issue);
				gone.Insert(character);
			}
		}
		foreach (IEntity g : gone)
			m_mIssued.Remove(g);

		// each seated character carries exactly the radios its seat calls for
		float now = GetGame().GetWorld().GetWorldTime();
		foreach (IEntity character, string seatName : seated)
		{
			R3D_CrewRadioIssue issue = m_mIssued.Get(character);
			if (!issue)
			{
				issue = new R3D_CrewRadioIssue();
				m_mIssued.Insert(character, issue);
			}
			issue.m_sSeat = seatName;
			bool ic = m_aIntercomSeats.Contains(seatName) && m_iIntercomChannel >= 0;
			bool lr = m_aLongRangeSeats.Contains(seatName);
			SCR_InventoryStorageManagerComponent inv = SCR_InventoryStorageManagerComponent.Cast(character.FindComponent(SCR_InventoryStorageManagerComponent));

			// radios the seat no longer calls for, or that left the character (dropped, handed over)
			if (issue.m_Intercom && (!ic || !IsCarriedBy(issue.m_Intercom, character)))
			{
				Delete(inv, character, issue.m_Intercom);
				issue.m_Intercom = null;
			}
			if (issue.m_LongRange && (!lr || !IsCarriedBy(issue.m_LongRange, character)))
			{
				Delete(inv, character, issue.m_LongRange);
				issue.m_LongRange = null;
			}

			// missing ones; a failed insert (no room) is retried every RETRY_MS
			if (((ic && !issue.m_Intercom) || (lr && !issue.m_LongRange)) && now >= issue.m_fRetryAt)
			{
				if (ic && !issue.m_Intercom)
					issue.m_Intercom = Issue(character, m_sIntercom, true);
				if (lr && !issue.m_LongRange)
					issue.m_LongRange = Issue(character, m_sLongRangeRadio, false);
				if ((ic && !issue.m_Intercom) || (lr && !issue.m_LongRange))
					issue.m_fRetryAt = now + RETRY_MS;
			}

			// the intercom stays on this aircraft's own channel even if someone retunes it
			if (issue.m_Intercom)
			{
				BaseRadioComponent radio = BaseRadioComponent.Cast(issue.m_Intercom.FindComponent(BaseRadioComponent));
				if (radio && radio.GetTransceiver(0) && radio.GetTransceiver(0).GetFrequency() != GetIntercomFrequency())
					radio.GetTransceiver(0).SetFrequency(GetIntercomFrequency());
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Item sits somewhere under the character (seated characters are themselves children of the aircraft,
	//! so GetRootParent cannot be used)
	protected static bool IsCarriedBy(IEntity item, IEntity character)
	{
		IEntity p = item.GetParent();
		while (p)
		{
			if (p == character)
				return true;
			p = p.GetParent();
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected void CollectSeats(IEntity entity, notnull map<IEntity, string> seated)
	{
		BaseCompartmentManagerComponent mgr = BaseCompartmentManagerComponent.Cast(entity.FindComponent(BaseCompartmentManagerComponent));
		if (!mgr)
			return;
		array<BaseCompartmentSlot> slots = {};
		mgr.GetCompartments(slots);
		foreach (BaseCompartmentSlot s : slots)
		{
			IEntity occupant = s.GetOccupant();
			if (!occupant)
				continue;
			CompartmentAccessComponent access = CompartmentAccessComponent.Cast(occupant.FindComponent(CompartmentAccessComponent));
			if (access && access.IsGettingOut())
				continue;
			SCR_CharacterControllerComponent ctrl = SCR_CharacterControllerComponent.Cast(occupant.FindComponent(SCR_CharacterControllerComponent));
			if (ctrl && ctrl.IsDead())
				continue;
			seated.Set(occupant, s.GetCompartmentUniqueName());
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Spawn one radio, tune it and put it into the character's inventory. Null when that failed.
	protected IEntity Issue(IEntity character, ResourceName prefab, bool intercom)
	{
		SCR_InventoryStorageManagerComponent inv = SCR_InventoryStorageManagerComponent.Cast(character.FindComponent(SCR_InventoryStorageManagerComponent));
		Resource res = Resource.Load(prefab);
		if (!inv || !res || !res.IsValid())
			return null;
		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		character.GetTransform(params.Transform);
		IEntity item = GetGame().SpawnEntityPrefab(res, GetOwner().GetWorld(), params);
		if (!item)
			return null;

		BaseRadioComponent radio = BaseRadioComponent.Cast(item.FindComponent(BaseRadioComponent));
		if (!radio || radio.TransceiversCount() < 1)
		{
			Print(string.Format("R3D crew radio: %1 is not a radio", prefab), LogLevel.WARNING);
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			return null;
		}
		radio.SetPower(true);
		SCR_Faction faction = SCR_Faction.Cast(SCR_Faction.GetEntityFaction(character));
		if (faction)
			radio.SetEncryptionKey(faction.GetFactionRadioEncryptionKey());
		if (intercom)
			radio.GetTransceiver(0).SetFrequency(GetIntercomFrequency());
		else if (faction && faction.GetFactionRadioFrequency() > 0)
			radio.GetTransceiver(0).SetFrequency(faction.GetFactionRadioFrequency());

		if (!inv.TryInsertItem(item))
		{
			Print(string.Format("R3D crew radio: no inventory room for %1 on %2", prefab, character), LogLevel.WARNING);
			SCR_EntityHelper.DeleteEntityAndChildren(item);
			return null;
		}
		Print(string.Format("R3D crew radio: issued %1 (ch1 %2 kHz, range %3 m)", prefab.GetPath(), radio.GetTransceiver(0).GetFrequency(), radio.GetTransceiver(0).GetRange()), LogLevel.NORMAL);
		return item;
	}

	//------------------------------------------------------------------------------------------------
	protected void TakeBack(IEntity character, R3D_CrewRadioIssue issue)
	{
		SCR_InventoryStorageManagerComponent inv;
		if (character)
			inv = SCR_InventoryStorageManagerComponent.Cast(character.FindComponent(SCR_InventoryStorageManagerComponent));
		int n = Delete(inv, character, issue.m_Intercom) + Delete(inv, character, issue.m_LongRange);
		issue.m_Intercom = null;
		issue.m_LongRange = null;
		if (n > 0)
			Print(string.Format("R3D crew radio: took back %1 radio(s)", n), LogLevel.NORMAL);
	}

	//------------------------------------------------------------------------------------------------
	protected int Delete(SCR_InventoryStorageManagerComponent inv, IEntity character, IEntity item)
	{
		if (!item)
			return 0;
		// through the inventory while the owner still carries it, else (dropped, handed over, owner gone) directly
		if (!inv || !IsCarriedBy(item, character) || !inv.TryDeleteItem(item))
			SCR_EntityHelper.DeleteEntityAndChildren(item);
		return 1;
	}
}
