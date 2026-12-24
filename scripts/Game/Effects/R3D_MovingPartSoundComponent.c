[ComponentEditorProps(category: "R3D/Aircraft", description: "Sounds of moving parts (ramp, doors, canopy): plays while a bone really moves, and when it stops")]
class R3D_MovingPartSoundComponentClass : R3D_AircraftFrameComponentClass
{
}

//! One moving part: the bone that carries it, how to tell that it is shut, and its sound events. The events are looked
//! up in the aircraft's own sound component, so each aircraft mod picks its sounds. Every event may be left empty.
[BaseContainerProps(), BaseContainerCustomTitleField("m_sBone")]
class R3D_MovingPartSound
{
	[Attribute("", UIWidgets.EditBox, "Bone that turns or slides with the part")]
	string m_sBone;

	[Attribute("0 0 0", UIWidgets.Coords, "Where the sound comes from: offset in the aircraft from the bone's own position, m")]
	vector m_vOffset;

	[Attribute("", UIWidgets.EditBox, "Signal that says whether the part is shut (ramps); empty: use the door index")]
	string m_sSignal;

	[Attribute("0", UIWidgets.EditBox, "The part is shut while the signal is within half a unit of this value")]
	float m_fShutValue;

	[Attribute("-1", UIWidgets.EditBox, "Door of the aircraft's compartment manager (index in its door list) that says whether the part is shut")]
	int m_iDoorIndex;

	[Attribute("", UIWidgets.EditBox, "Played as the shut part starts to open")]
	string m_sOpenStart;

	[Attribute("", UIWidgets.EditBox, "Played as the part comes to rest anywhere but shut")]
	string m_sOpenStop;

	[Attribute("", UIWidgets.EditBox, "Played as an open part starts to move")]
	string m_sCloseStart;

	[Attribute("", UIWidgets.EditBox, "Played as the part comes to rest shut")]
	string m_sCloseStop;

	[Attribute("", UIWidgets.EditBox, "Played while the part moves and ended when it stops (a loop, or one long enough)")]
	string m_sMove;

	int m_iBone = -1;
	int m_iSignal = -1;
	bool m_bReady;			// seen at rest at least once: it does not sound while the aircraft is being set up
	bool m_bMoving;
	bool m_bResumed;		// the camera has just come into range: a part already under way gets no start sound
	bool m_bWasShut;		// at the last rest
	float m_fStill;			// time without movement, s
	vector m_vLast[4];
	bool m_bHasLast;
	AudioHandle m_MoveHandle = AudioHandle.Invalid;
}

//! Watches the bones of the aircraft's moving parts and plays their sounds. It follows what the part does on screen, not
//! the switch: the sound lasts as long as the movement, also when it is reversed or stopped half way, and every machine
//! hears what it sees without any network traffic. Nothing runs on a dedicated server.
class R3D_MovingPartSoundComponent : R3D_AircraftFrameComponent
{
	[Attribute("", UIWidgets.Object, "Moving parts with sound")]
	protected ref array<ref R3D_MovingPartSound> m_aParts;

	[Attribute("150", UIWidgets.EditBox, "Parts are watched only while the camera is this near, m")]
	protected float m_fRange;

	protected static const float STEP = 0.05;			// time between two looks at the bones, s
	protected static const float MIN_TURN = 0.0175;		// slower than this is standing still, rad/s (1 deg/s)
	protected static const float MIN_SLIDE = 0.01;		// the same for sliding parts, m/s
	protected static const float STILL_TIME = 0.15;		// still this long: the part has stopped, s
	protected static const float MAX_STEP = 0.5;		// a longer gap (the game froze) says nothing about movement, s
	protected static const float SETTLE_TIME = 1;		// still this long after spawning: ready to sound, s

	protected SoundComponent m_Sound;
	protected SignalsManagerComponent m_Signals;
	protected BaseCompartmentManagerComponent m_Doors;
	protected float m_fSince;
	protected int m_iPlayed;
	protected bool m_bInRange;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aParts || m_aParts.IsEmpty())
			return;
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Doors = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		if (m_Sound)
			SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		Silence();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override protected void EOnDeactivate(IEntity owner)
	{
		Silence();
		super.EOnDeactivate(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		super.EOnFrame(owner, timeSlice);
		m_fSince += timeSlice;
		if (m_fSince < STEP)
			return;
		float dt = m_fSince;
		m_fSince = 0;

		vector cam[4];
		owner.GetWorld().GetCurrentCamera(cam);
		Animation anim = owner.GetAnimation();
		if (!anim || vector.DistanceSq(cam[3], owner.GetOrigin()) > m_fRange * m_fRange)
		{
			if (m_bInRange)
				Silence();
			m_bInRange = false;
			return;
		}
		m_bInRange = true;
		foreach (R3D_MovingPartSound part : m_aParts)
			UpdatePart(anim, part, dt);
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdatePart(Animation anim, R3D_MovingPartSound part, float dt)
	{
		if (part.m_iBone == -1)
		{
			part.m_iBone = anim.GetBoneIndex(part.m_sBone);
			if (part.m_iBone == -1)
				return;
		}
		vector now[4];
		if (!anim.GetBoneMatrix(part.m_iBone, now))
			return;
		if (dt > MAX_STEP)
			part.m_bHasLast = false;
		bool moved;
		if (part.m_bHasLast)
		{
			moved = vector.Distance(now[3], part.m_vLast[3]) > MIN_SLIDE * dt;
			// for a small turn the longest change of the three axes is the angle in radians
			for (int k = 0; k < 3 && !moved; k++)
				moved = vector.Distance(now[k], part.m_vLast[k]) > MIN_TURN * dt;
		}
		for (int k = 0; k < 4; k++)
			part.m_vLast[k] = now[k];
		if (!part.m_bHasLast)
		{
			part.m_bHasLast = true;
			return;
		}

		if (moved)
			part.m_fStill = 0;
		else
			part.m_fStill += dt;

		if (!part.m_bReady)
		{
			if (part.m_fStill < SETTLE_TIME)
				return;
			part.m_bReady = true;
			part.m_bWasShut = IsShut(part);
			return;
		}

		vector at = now[3] + part.m_vOffset;
		if (moved && !part.m_bMoving)
		{
			part.m_bMoving = true;
			if (!part.m_bResumed)
			{
				if (part.m_bWasShut)
					Play(part.m_sOpenStart, at);
				else
					Play(part.m_sCloseStart, at);
			}
			part.m_MoveHandle = Play(part.m_sMove, at);
		}
		else if (moved && part.m_MoveHandle == AudioHandle.Invalid)
		{
			part.m_MoveHandle = Play(part.m_sMove, at);	// it was refused before
		}
		else if (part.m_bMoving && part.m_fStill >= STILL_TIME)
		{
			part.m_bMoving = false;
			EndMove(part);
			part.m_bWasShut = IsShut(part);
			if (part.m_bWasShut)
				Play(part.m_sCloseStop, at);
			else
				Play(part.m_sOpenStop, at);
		}
		if (part.m_fStill >= STILL_TIME)
		{
			if (part.m_bResumed)
				part.m_bWasShut = IsShut(part);
			part.m_bResumed = false;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsShut(R3D_MovingPartSound part)
	{
		if (!part.m_sSignal.IsEmpty())
		{
			if (!m_Signals)
				return false;
			if (part.m_iSignal == -1)
				part.m_iSignal = m_Signals.FindSignal(part.m_sSignal);
			return part.m_iSignal != -1 && Math.AbsFloat(m_Signals.GetSignalValue(part.m_iSignal) - part.m_fShutValue) < 0.5;
		}
		return m_Doors && part.m_iDoorIndex >= 0 && !m_Doors.IsDoorOpen(part.m_iDoorIndex);
	}

	//------------------------------------------------------------------------------------------------
	protected AudioHandle Play(string soundEvent, vector offset)
	{
		if (soundEvent.IsEmpty())
			return AudioHandle.Invalid;
		AudioHandle handle = m_Sound.SoundEventOffset(soundEvent, offset);
		if (handle != AudioHandle.Invalid)
			m_iPlayed++;
		return handle;
	}

	//------------------------------------------------------------------------------------------------
	protected void EndMove(R3D_MovingPartSound part)
	{
		if (m_Sound && part.m_MoveHandle != AudioHandle.Invalid)
			m_Sound.Terminate(part.m_MoveHandle);
		part.m_MoveHandle = AudioHandle.Invalid;
	}

	//------------------------------------------------------------------------------------------------
	//! Ends every sound. A part that was ready carries on from what it does when it is watched again
	protected void Silence()
	{
		if (!m_aParts)
			return;
		foreach (R3D_MovingPartSound part : m_aParts)
		{
			if (part.m_bMoving)
				EndMove(part);
			part.m_bMoving = false;
			part.m_bResumed = true;
			part.m_bHasLast = false;
			part.m_fStill = 0;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! For tests: how many sounds were started, and whether part i counts as moving
	int CountPlayed()
	{
		return m_iPlayed;
	}

	bool IsPartMoving(int i)
	{
		return m_aParts && m_aParts.IsIndexValid(i) && m_aParts[i].m_bMoving;
	}
}
