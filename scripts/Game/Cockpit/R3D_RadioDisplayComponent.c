//! Arma Reforger: shows the radios the crew carries on a cockpit screen, as they are set in the game's own radio menu.
//! Text fields (R3D_MFDLine), s = seat in the order of m_aSeats and n = channel, both from 1:
//!   {COM_s_n}    the frequency as the radio menu writes it, "38.5 MHz"; empty without such a channel
//!   {COM_s_n_N}  the channel's name (the platoon or a group), INTERCOM on the aircraft's own channel
//!   {COM_s_n_A}  ">" on the channel the viewer talks on (each player's own; other seats show none)
//! The viewer's own seat reads their radio menu entries directly. The other seats come from the server, which knows what
//! everyone carries: a player's machine may not have the items another player carries.
[ComponentEditorProps(category: "R3D/Cockpit", description: "Supplies the crew's radio channels as MFD text fields")]
class R3D_RadioDisplayComponentClass : R3D_MFDTextComponentClass
{
}

//! One channel of a seat
class R3D_RadioLine
{
	int m_iFrequency;	// kHz, as the radio has it
	bool m_bIntercom;
	bool m_bOn;
	bool m_bActive;
	int m_iOrder;
	int m_iRadio;	// replication id of the radio
	int m_iChannel;

	//------------------------------------------------------------------------------------------------
	//! Every machine finds the radios in an order of its own: hand radios before backpack radios, then by replication id
	//! (the crew's own before those of the aircraft), then by channel, so all of them show the same list
	static R3D_RadioLine Create(BaseTransceiver transceiver, int channel, bool backpack)
	{
		R3D_RadioLine line = new R3D_RadioLine();
		BaseRadioComponent radio = transceiver.GetRadio();
		line.m_iFrequency = transceiver.GetFrequency();
		line.m_bOn = radio.IsPowered();
		line.m_iChannel = channel;
		if (backpack)
			line.m_iOrder = 1;
		RplComponent rpl = RplComponent.Cast(radio.GetOwner().FindComponent(RplComponent));
		if (rpl)
			line.m_iRadio = rpl.Id();
		return line;
	}

	bool IsBefore(R3D_RadioLine other)
	{
		if (m_iOrder != other.m_iOrder)
			return m_iOrder < other.m_iOrder;
		if (m_iRadio != other.m_iRadio)
			return m_iRadio < other.m_iRadio;
		return m_iChannel < other.m_iChannel;
	}

	void InsertInto(array<ref R3D_RadioLine> lines)
	{
		int at = 0;
		while (at < lines.Count() && lines[at].IsBefore(this))
			at++;
		lines.InsertAt(this, at);
	}
}

class R3D_RadioDisplayComponent : R3D_MFDTextComponent
{
	[Attribute("Pilot Copilot", UIWidgets.EditBox, "Seats shown (compartment unique names), space separated")]
	protected string m_sSeats;

	static const int CHECK_MS = 500;
	static const int LOCAL_MS = 100;		// how often the viewer's own entries are read while a screen asks for them
	static const int MAX_LINES = 6;		// a seat
	// a channel is sent as its frequency in kHz times 4, plus these
	static const int INTERCOM = 1;
	static const int OFF = 2;

	protected ref array<string> m_aSeats = {};

	[RplProp()]
	protected ref array<int> m_aChannels = {};	// MAX_LINES a seat, 0: none

	protected ref array<ref R3D_RadioLine> m_aLocal = {};
	protected int m_iLocalSeat = -1;
	protected float m_fLocalAt = -1;
	protected R3D_CrewRadioComponent m_CrewRadio;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_sSeats.Split(" ", m_aSeats, true);
		m_CrewRadio = R3D_CrewRadioComponent.Cast(owner.FindComponent(R3D_CrewRadioComponent));
		if (!GetGame().InPlayMode() || !Replication.IsServer())
			return;
		GetGame().GetCallqueue().CallLater(Check, CHECK_MS, true);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Check);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Server: what the crew carries now
	protected void Check()
	{
		array<int> now = {};
		foreach (string seat : m_aSeats)
		{
			array<int> lines = {};
			IEntity occupant = Occupant(seat);
			if (occupant)
				ReadRadios(occupant, lines);
			for (int i = 0; i < MAX_LINES; i++)
			{
				if (i < lines.Count())
					now.Insert(lines[i]);
				else
					now.Insert(0);
			}
		}
		if (IsSame(now, m_aChannels))
			return;
		m_aChannels = now;
		Replication.BumpMe();
	}

	protected static bool IsSame(array<int> a, array<int> b)
	{
		if (a.Count() != b.Count())
			return false;
		foreach (int i, int v : a)
		{
			if (v != b[i])
				return false;
		}
		return true;
	}

	//! Who sits in the seat of this name, on the aircraft or on one of its parts
	protected IEntity Occupant(string seat)
	{
		IEntity found = OccupantOf(GetOwner(), seat);
		IEntity part = GetOwner().GetChildren();
		while (part && !found)
		{
			found = OccupantOf(part, seat);
			part = part.GetSibling();
		}
		return found;
	}

	protected static IEntity OccupantOf(IEntity entity, string seat)
	{
		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(entity.FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return null;
		array<BaseCompartmentSlot> slots = {};
		manager.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot.GetCompartmentUniqueName() == seat)
				return slot.GetOccupant();
		}
		return null;
	}

	//! The channels of all radios the character carries
	protected void ReadRadios(IEntity character, array<int> lines)
	{
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(character.FindComponent(SCR_InventoryStorageManagerComponent));
		if (!inventory)
			return;
		array<typename> query = {SCR_RadioComponent};
		array<IEntity> items = {};
		inventory.FindItemsWithComponents(items, query, EStoragePurpose.PURPOSE_ANY);
		array<ref R3D_RadioLine> sorted = {};
		foreach (IEntity item : items)
		{
			SCR_RadioComponent gadget = SCR_RadioComponent.Cast(item.FindComponent(SCR_RadioComponent));
			BaseRadioComponent radio = BaseRadioComponent.Cast(item.FindComponent(BaseRadioComponent));
			if (!gadget || !radio)
				continue;
			for (int i = 0; i < radio.TransceiversCount(); i++)
				R3D_RadioLine.Create(radio.GetTransceiver(i), i, gadget.GetType() == EGadgetType.RADIO_BACKPACK).InsertInto(sorted);
		}
		foreach (R3D_RadioLine line : sorted)
		{
			int value = line.m_iFrequency * 4;
			if (m_CrewRadio && line.m_iFrequency == m_CrewRadio.GetIntercomFrequency())
				value += INTERCOM;
			if (!line.m_bOn)
				value += OFF;
			lines.Insert(value);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The viewer's own entries of the radio menu; m_iLocalSeat -1 when they sit in none of the seats
	protected void ReadLocal()
	{
		float now = GetGame().GetWorld().GetWorldTime();
		if (m_fLocalAt >= 0 && now - m_fLocalAt < LOCAL_MS)
			return;
		m_fLocalAt = now;
		m_iLocalSeat = -1;
		m_aLocal.Clear();
		PlayerController player = GetGame().GetPlayerController();
		if (!player)
			return;
		IEntity character = player.GetControlledEntity();
		SCR_VONController von = SCR_VONController.Cast(player.FindComponent(SCR_VONController));
		BaseCompartmentSlot slot = R3D_CrewAccess.SeatIn(GetOwner(), character);
		if (!von || !slot)
			return;
		m_iLocalSeat = m_aSeats.Find(slot.GetCompartmentUniqueName());
		if (m_iLocalSeat == -1)
			return;

		SCR_VONEntry active = von.GetActiveEntry();
		array<ref SCR_VONEntry> entries = {};
		von.GetVONEntries(entries);
		foreach (SCR_VONEntry e : entries)
		{
			SCR_VONEntryRadio entry = SCR_VONEntryRadio.Cast(e);
			if (!entry || !entry.GetTransceiver() || !entry.GetGadget())
				continue;
			BaseTransceiver transceiver = entry.GetTransceiver();
			BaseRadioComponent radio = transceiver.GetRadio();
			if (radio.IsEditorRadio())
				continue;	// a Game Master's own radio, not one that is carried
			int channel = 0;
			while (channel < radio.TransceiversCount() - 1 && radio.GetTransceiver(channel) != transceiver)
				channel++;
			R3D_RadioLine line = R3D_RadioLine.Create(transceiver, channel, entry.IsLongRange());
			line.m_bActive = entry == active;
			line.m_bIntercom = IsIntercom(line.m_iFrequency);
			line.InsertInto(m_aLocal);
		}
	}

	//! The intercom's channel is only known to the server: it is marked in what the server sent
	protected bool IsIntercom(int frequency)
	{
		foreach (int c : m_aChannels)
		{
			if (c / 4 == frequency && (c & INTERCOM) != 0)
				return true;
		}
		return false;
	}

	//! Channel of a seat, both from 0; null when there is none
	R3D_RadioLine GetLine(int seat, int channel)
	{
		if (seat < 0 || channel < 0 || channel >= MAX_LINES)
			return null;
		ReadLocal();
		if (seat == m_iLocalSeat)
		{
			if (m_aLocal.IsIndexValid(channel))
				return m_aLocal[channel];
			return null;
		}
		int i = seat * MAX_LINES + channel;
		if (!m_aChannels.IsIndexValid(i) || m_aChannels[i] == 0)
			return null;
		R3D_RadioLine line = new R3D_RadioLine();
		line.m_iFrequency = m_aChannels[i] / 4;
		line.m_bIntercom = (m_aChannels[i] & INTERCOM) != 0;
		line.m_bOn = (m_aChannels[i] & OFF) == 0;
		return line;
	}

	//! As the radio menu writes it (SCR_VONEntryRadio)
	static string FrequencyText(int kHz)
	{
		float mhz = Math.Round(kHz * 0.1) * 0.01;
		return mhz.ToString(3, 1) + " " + WidgetManager.Translate("#AR-VON_FrequencyUnits_MHz");
	}

	override bool TextField(string f, out string text)
	{
		if (!f.StartsWith("COM_"))
			return false;
		array<string> parts = {};
		f.Split("_", parts, true);
		if (parts.Count() < 3)
			return false;
		text = "";
		R3D_RadioLine line = GetLine(parts[1].ToInt() - 1, parts[2].ToInt() - 1);
		if (!line)
			return true;
		if (parts.Count() == 3)
		{
			text = FrequencyText(line.m_iFrequency);
			return true;
		}
		if (parts[3] == "A")
		{
			if (line.m_bActive)
				text = ">";
		}
		else if (parts[3] == "N")
		{
			if (!line.m_bOn)
				text = "OFF";
			else if (line.m_bIntercom)
				text = "INTERCOM";
			else if (GetGame().GetPlayerController())
				text = WidgetManager.Translate(SCR_VONMenu.GetKnownChannel(line.m_iFrequency));
		}
		return true;
	}
}
