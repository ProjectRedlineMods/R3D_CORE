class R3D_ParachuteBoardingClass : R3D_ParachuteClothClass
{
}

//! Putting the jumper under the canopy, and their weight on it
class R3D_ParachuteBoarding : R3D_ParachuteCloth
{
	[Attribute("", UIWidgets.ResourceNamePicker, "Model of the harness, the pack and the reserve on the jumper, made for how they hang in this canopy (origin at their feet)", "xob", category: "Canopy")]
	protected ResourceName m_sHarness;

	[Attribute("", UIWidgets.ResourceNamePicker, "Jumper: the pack this canopy comes out of, an item for the parachute slot (R3D_ParachutePackComponent). A jumper without one is given it", "et", category: "Parachute|Cloth")]
	protected ResourceName m_sPack;

	[Attribute("", UIWidgets.ResourceNamePicker, "Jumper: straps their own backpack hangs on, below the reserve", "xob", category: "Parachute|Cloth")]
	protected ResourceName m_sRucksackStraps;

	[Attribute("", UIWidgets.ResourceNamePicker, "Jumper: the case a backpack radio is carried in", "xob", category: "Parachute|Cloth")]
	protected ResourceName m_sRadioCase;

	//! The pack of a canopy prefab ("": none)
	static ResourceName PackOf(ResourceName canopyPrefab)
	{
		IEntityComponentSource chute = SCR_BaseContainerTools.FindComponentSource(Resource.Load(canopyPrefab), ZEL_ParachuteComponent);
		ResourceName pack;
		if (chute)
			chute.Get("m_sPack", pack);
		return pack;
	}

	//! The canopy somebody sits in, or null
	static ZEL_ParachuteComponent CanopyOf(notnull ChimeraCharacter who)
	{
		if (!who.GetCompartmentAccessComponent())
			return null;
		BaseCompartmentSlot seat = who.GetCompartmentAccessComponent().GetCompartment();
		if (!seat || !seat.GetOwner())
			return null;
		return ZEL_ParachuteComponent.Cast(seat.GetOwner().FindComponent(ZEL_ParachuteComponent));
	}

	//! This machine draws the harness with the opened pack
	bool IsHarnessShown()
	{
		return m_Harness != null;
	}

	protected bool m_bPackUsed;

	//! Server: a jumper who came without a parachute wears this canopy's from now on, and the pack is gone once they
	//! have left the canopy. Not for one launched from an ejection seat.
	protected void UpdatePack()
	{
		if (!m_bJumper || m_fLaunchTime > 0 || m_sPack.IsEmpty() || m_bPackUsed)
			return;
		if (JumperAboard())
		{
			// the one this canopy came out of, wherever it is put meanwhile
			R3D_ParachutePackComponent worn = R3D_ParachutePackComponent.WornBy(GetLoad());
			if (!m_bPackNoted && worn)
			{
				m_UsedPack = worn.GetOwner();
				m_bPackNoted = true;	// once: one put on later is a fresh one
			}
			return;
		}
		if (!m_bWasAboard)
			return;
		m_bPackUsed = !m_UsedPack || R3D_ParachutePackComponent.Remove(m_UsedPack);
	}
	protected IEntity m_UsedPack;
	protected bool m_bPackNoted;

	protected float m_fWeighIn;					// s until the jumper is weighed again
	protected bool m_bBoardFromSeat;			// the last boarding request was made from a seat in the aircraft
	protected bool m_bBoarded;					// jumper's machine: they got in
	protected float m_fBoardAskedAt = -10;
	protected int m_iBoardTries;
	protected bool m_bAborted;

	protected bool m_bWasAboard;				// server: the jumper has been in the seat
	static const float LEAVE_SEAT_WITHIN = 3;	// s: later than this nobody is taken out of the aircraft's seat any more
	static const float BOARD_WAIT = 8;			// s the server waits for a jumper still in the aircraft (longer: a slow connection)
	static const float BOARD_WAIT_LAUNCH = 4;	// s the same for an ejection seat, which can then be used again
	static const float CALLED_OFF_WAIT = 3;		// s from telling the jumper's machine to stay seated to taking the canopy away
	[RplProp()]
	protected bool m_bCalledOff;				// nobody leaves a seat for this canopy any more
	protected float m_fCalledOffAt = -1;		// server: s
	static const float BOARD_WAIT_OUT = 25;		// s for one already out of it
	protected float m_fFirstTryAt = -1;			// jumper's machine: s, first try to get in

	//! Server: this canopy waits for its jumper no longer. One still in the aircraft's seat is first told to stay there:
	//! their machine may be about to leave it.
	protected bool HasGivenUp()
	{
		float now = Now();
		bool seated = IsInOtherSeat();
		if (m_fCalledOffAt >= 0)
		{
			if (seated)
				return now - m_fCalledOffAt > CALLED_OFF_WAIT;
			// they had left it already: falling, so the canopy goes on waiting
			m_fCalledOffAt = -1;
			m_bCalledOff = false;
			Replication.BumpMe();
			return false;
		}
		if (now - m_fDeployedAt <= BoardWait())
			return false;
		if (!seated)
			return true;
		m_fCalledOffAt = now;
		m_bCalledOff = true;
		Replication.BumpMe();
		return false;
	}

	//! The jumper sits somewhere else than in this canopy
	protected bool IsInOtherSeat()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		return c && c.GetCompartmentAccessComponent() && c.GetCompartmentAccessComponent().GetCompartment() && !JumperAboard();
	}

	//! Server: s until the canopy of a jumper who does not get in is taken away
	protected float BoardWait()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		if (!c || !c.GetCharacterController() || c.GetCharacterController().IsDead())
			return 4;
		if (!c.GetCompartmentAccessComponent() || !c.GetCompartmentAccessComponent().GetCompartment())
			return BOARD_WAIT_OUT;
		if (m_fLaunchTime > 0)
			return BOARD_WAIT_LAUNCH;
		return BOARD_WAIT;
	}

	//! Server: made for somebody who has not got into it yet
	bool IsWaitingForJumper()
	{
		return m_bJumper && !m_bWasAboard && !m_bCut && !m_bAborted && !JumperAboard();
	}

	//! The jumper sits in this canopy (as every machine sees the replicated seat)
	bool JumperAboard()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		if (!c || !c.GetCompartmentAccessComponent())
			return false;
		BaseCompartmentSlot seat = c.GetCompartmentAccessComponent().GetCompartment();
		return seat && seat.GetOwner() == GetOwner();
	}

	protected IEntity m_Harness;	// this machine's own model of it

	//! Every machine that draws: the harness and the pack on a jumper, from the moment they are in this canopy until they
	//! are down. Not on somebody launched from an ejection seat, who sits in the seat's own straps.
	protected void UpdateHarness()
	{
		if (System.IsConsoleApp())
			return;
		bool wear = m_bJumper && m_fLaunchTime <= 0 && !m_bLanded && !m_bCut && JumperAboard();
		if (wear)
			ShowRucksack();
		else
			PutRucksackBack();
		// closed on the back until the canopy opens (R3D_ParachutePackComponent)
		bool opened = wear && m_bOpen;
		if (opened == (m_Harness != null) || m_sHarness.IsEmpty())
			return;
		if (opened)
			m_Harness = R3D_LocalModel.Attach(GetOwner(), m_sHarness);
		else
			SCR_EntityHelper.DeleteEntityAndChildren(m_Harness);
	}

	[Attribute("0 0.84 0.17", UIWidgets.EditBox, "Jumper: where the top of their own rucksack hangs, below the reserve, from between the feet, m", category: "Parachute|Cloth")]
	protected vector m_vRucksackTop;

	protected ref R3D_FrontRucksack m_Rucksack = new R3D_FrontRucksack();

	protected void ShowRucksack()
	{
		m_Rucksack.SetRadioCase(m_sRadioCase);
		m_Rucksack.Show(GetLoad(), GetOwner(), m_vRucksackTop, m_sRucksackStraps);
	}

	protected void PutRucksackBack()
	{
		m_Rucksack.PutBack();
	}


	//! Where it is simulated: equipment dropped or taken on the way down counts within a second
	protected void WeighJumper(float timeSlice)
	{
		if (m_bCut)
			return;
		m_fWeighIn -= timeSlice;
		if (m_fWeighIn > 0)
			return;
		m_fWeighIn = 1;
		IEntity jumper = GetLoad();
		if (!jumper)
			return;
		float mass = JumperMass(jumper);
		if (Math.AbsFloat(mass - m_fLoadMass) < 0.1)
			return;
		m_fLoadMass = mass;
		ApplyMass();
	}

	//------------------------------------------------------------------------------------------------
	//! Jumper's machine: into the canopy's seat
	protected void Board()
	{
		IEntity load = GetLoad();
		if (!load)
			return;
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(load.FindComponent(SCR_CompartmentAccessComponent));
		if (!access)
			return;
		BaseCompartmentSlot current = access.GetCompartment();
		if (current && current.GetOwner() == GetOwner())
		{
			m_bBoarded = true;
			return;
		}
		// still seated in the aircraft: out of that seat at the canopy first (in the same frame, so not falling yet)
		bool inOther = current != null;
		// the character is controlled where it is owned: board only there
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		if (loadRpl && !loadRpl.IsOwner())
			return;
		BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(GetOwner().FindComponent(BaseCompartmentManagerComponent));
		if (!seats)
			return;
		// a request is in progress (getting in takes a moment): ask again only after a second
		float now = Now();
		// too late to leave the aircraft: the server is about to take this canopy away
		if (m_fFirstTryAt < 0)
			m_fFirstTryAt = now;
		if (inOther && (m_bCalledOff || now - m_fFirstTryAt > LEAVE_SEAT_WITHIN))
			return;
		float again = 1;
		// launched out of an aircraft: the first request is lost while they are still getting out of that seat, so it is
		// repeated as soon as they are out (a whole second behind at speed leaves them far from the aircraft)
		if (m_fLaunchTime > 0 && !inOther && !access.IsGettingOut())
		{
			again = 0.1;
			if (m_bBoardFromSeat)
				again = 0;
		}
		if (access.IsGettingIn() || now - m_fBoardAskedAt < again)
			return;
		m_fBoardAskedAt = now;
		m_bBoardFromSeat = inOther;
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		bool asked;
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot.GetOccupant())
				continue;
			if (inOther)
			{
				vector exitMat[4];
				GetOwner().GetTransform(exitMat);
				access.GetOutVehicle_NoDoor(exitMat, false, true);
			}
			// straight into the seat (no walk to a door), then the normal get-in
			asked = access.GetInVehicle(GetOwner(), slot, true, -1, ECloseDoorAfterActions.INVALID, false);
			if (!asked)
				asked = access.GetInVehicle(GetOwner(), slot, true, 0, ECloseDoorAfterActions.INVALID, false);
			if (!asked)
				asked = access.MoveInVehicle(GetOwner(), slot.GetType(), false, slot);
			break;
		}
		m_iBoardTries++;
		if (m_iBoardTries <= 3)
		{
			CharacterControllerComponent ctl = CharacterControllerComponent.Cast(load.FindComponent(CharacterControllerComponent));
			Print(string.Format("ZEL_ParachuteComponent: boarding %1 (try %2): from another vehicle %3, request %4, seated now %5, falling %6, alive %7", load, m_iBoardTries, inOther, asked, access.IsInCompartment(), ctl && ctl.IsFalling(), ctl && !ctl.IsDead()));
		}
	}

	//! A player hangs under this canopy. Others are not caught by trees: they could not decide to cut away, so they come
	//! down past the branches and land.
	protected bool PlayerJumps()
	{
		IEntity jumper = GetLoad();
		return jumper && GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(jumper) > 0;
	}
}
