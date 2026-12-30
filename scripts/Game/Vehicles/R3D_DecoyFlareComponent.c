//! Positions of the decoy mode knob
enum R3D_EDecoyMode
{
	STANDBY,	//!< off
	MANUAL,		//!< the crew releases a program
	SEMI,		//!< the display asks for a release when a guided projectile comes; the crew does it
	AUTO,		//!< released by itself
	BYPASS		//!< the crew releases one pair at a time
}

//! Where flares leave the aircraft
[BaseContainerProps()]
class R3D_DecoyLauncher
{
	[Attribute("0 0 0", UIWidgets.Coords, "Model space")]
	vector m_vPlace;

	[Attribute("0 -10 0", UIWidgets.Coords, "Speed at which a flare leaves, model space, m/s")]
	vector m_vSpeed;
}

//! A burning flare. Every machine flies its own from the same start; the server's are the ones that count.
class R3D_DecoyFlare
{
	vector m_vPlace;
	vector m_vVelocity;
	float m_fAge;
	ParticleEffectEntity m_Effect;
}

//! Server: a projectile that was drawn away
class R3D_DecoyedRound
{
	IEntity m_Round;
	MissileMoveComponent m_Move;
	float m_fMass = 1;
	ref R3D_DecoyFlare m_Flare;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Decoy flares against guided projectiles")]
class R3D_DecoyFlareComponentClass : R3D_MFDTextComponentClass
{
}

//! Arma Reforger: decoy flares. The aircraft's radar warning receiver finds guided projectiles in flight whichever mod they come
//! from (R3D_IncomingWatch). Each release gives every one of them that sees the flares one chance to follow a flare instead;
//! the server then pushes it that way against its own steering. A mod can use its own way: see GetOnDecoyed.
//! Rounds guided by a laser spot or a picture (R3D_GuidedMissileComponent) do not care for flares.
//! Needs R3D_RadarWarningReceiverComponent for SEMI and AUTO and to draw anything away.
//! Text fields: {DECOYS} flares left, {DECOYMODE} STBY MAN SEMI AUTO BYP, {DECOY} "RELEASE?" in SEMI while one comes, or "FLARES"
class R3D_DecoyFlareComponent : R3D_MFDTextComponent
{
	[Attribute("60", UIWidgets.EditBox, "Flares carried")]
	protected int m_iLoad;

	[Attribute("", UIWidgets.Object, "Launchers; each release uses all of them")]
	protected ref array<ref R3D_DecoyLauncher> m_aLaunchers;

	[Attribute("3", UIWidgets.EditBox, "Releases in a program")]
	protected int m_iProgram;

	[Attribute("0.4", UIWidgets.EditBox, "Seconds between the releases of a program")]
	protected float m_fInterval;

	[Attribute("3", UIWidgets.EditBox, "Seconds between programs in AUTO")]
	protected float m_fPause;

	[Attribute("0.35", UIWidgets.Slider, "Chance that one release draws a projectile away", "0 1 0.05")]
	protected float m_fChance;

	[Attribute("DecoyMode", UIWidgets.EditBox, "Vehicle signal of the mode knob (R3D_SignalStepAction)")]
	protected string m_sModeSignal;

	[Attribute("DecoyMaster", UIWidgets.EditBox, "Vehicle signal of the master switch; empty for none")]
	protected string m_sMasterSignal;

	[Attribute("{6A11C0A1AE0002F4}Particles/Vehicle/R3D_Decoy_Flare.ptc", UIWidgets.ResourceNamePicker, "Effect of a flare", "ptc")]
	protected ResourceName m_sEffect;

	[Attribute("", UIWidgets.EditBox, "Sound event of a release; empty for none")]
	protected string m_sSound;

	static const float LIFE = 5;			// s a flare burns
	static const float SCATTER = 0.15;		// how much the flares of one launcher differ in speed
	static const float DRAG = 0.45;			// share of its speed lost each second
	static const float VIEW = 0.5;			// cosine of the half angle in which a projectile sees a flare
	static const float SIGHT = 2500;		// m
	static const float PULL = 300;			// m/s2 at most towards the flare
	static const float REFILL_TIME = 30;	// s parked with everything off until the ground crew has loaded new ones

	[RplProp()]
	protected int m_iUsed;
	[RplProp(condition: RplCondition.OwnerOnly)]
	protected bool m_bIncoming;		// a guided projectile is on its way (for SEMI): only the pilot flying gets warnings
	[RplProp()]
	protected bool m_bBurning;		// flares are burning
	[RplProp()]
	protected bool m_bAI;			// an AI crew uses AUTO, whatever the knob says

	protected ref array<ref R3D_DecoyFlare> m_aFlares = {};
	// server
	protected ref array<ref R3D_DecoyedRound> m_aDecoyed = {};
	protected int m_iLeftInProgram;
	protected bool m_bJettison;		// the program is a jettison: it runs in any mode
	protected float m_fNextRelease;
	protected float m_fNextAuto;
	protected float m_fNextLook;
	protected float m_fParked;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected R3D_RadarWarningReceiverComponent m_Receiver;

	//! (IEntity projectile, IEntity aircraft, vector flare): a projectile was drawn away, on the server
	protected static ref ScriptInvoker s_OnDecoyed = new ScriptInvoker();
	static ScriptInvoker GetOnDecoyed()
	{
		return s_OnDecoyed;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!GetGame().InPlayMode() || !m_aLaunchers || m_aLaunchers.IsEmpty())
			return;
		m_Controller = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
		m_Receiver = R3D_RadarWarningReceiverComponent.Cast(owner.FindComponent(R3D_RadarWarningReceiverComponent));
		SetEventMask(owner, EntityEvent.FRAME);
	}

	override void OnDelete(IEntity owner)
	{
		foreach (R3D_DecoyFlare flare : m_aFlares)
		{
			if (flare.m_Effect)
				SCR_EntityHelper.DeleteEntityAndChildren(flare.m_Effect);
		}
		super.OnDelete(owner);
	}

	protected float Now()
	{
		return GetGame().GetWorld().GetWorldTime() * 0.001;
	}

	//------------------------------------------------------------------------------------------------
	int GetLeft()
	{
		return Math.Max(m_iLoad - m_iUsed, 0);
	}

	//! Whether this aircraft can release flares at all
	bool HasLaunchers()
	{
		return m_aLaunchers && !m_aLaunchers.IsEmpty();
	}

	R3D_EDecoyMode GetMode()
	{
		if (!m_Controller || !m_Controller.GetPowerStatus())
			return R3D_EDecoyMode.STANDBY;
		if (!m_sMasterSignal.IsEmpty() && m_Controller.GetSetSignal(m_sMasterSignal, 0) < 0.5)
			return R3D_EDecoyMode.STANDBY;
		return Math.Round(m_Controller.GetSetSignal(m_sModeSignal, 0));
	}

	//! Flares burning on this machine (for tests)
	int CountBurning()
	{
		return m_aFlares.Count();
	}

	//! Projectiles drawn away now, on the server (for tests)
	int CountDecoyed()
	{
		return m_aDecoyed.Count();
	}

	bool IsIncoming()
	{
		return m_bIncoming;
	}

	//! Why the crew cannot release now, "" when they can
	string WhyNotRelease()
	{
		if (GetMode() == R3D_EDecoyMode.STANDBY)
			return "Decoys on standby";
		if (GetLeft() == 0)
			return "No flares left";
		if (!R3D_CrewAccess.IsAirborne(GetOwner()))
			return "Only in flight";
		return "";
	}

	//! Why the crew cannot release everything now, "" when they can
	string WhyNotJettison()
	{
		if (!m_Controller || !m_Controller.GetPowerStatus())
			return "No power";
		if (GetLeft() == 0)
			return "No flares left";
		if (!R3D_CrewAccess.IsAirborne(GetOwner()))
			return "Only in flight";
		return "";
	}

	//! Server: a program, or one release in BYPASS
	void Release()
	{
		if (!Replication.IsServer() || m_bJettison || !WhyNotRelease().IsEmpty())
			return;
		m_iLeftInProgram = m_iProgram;
		if (GetMode() == R3D_EDecoyMode.BYPASS)
			m_iLeftInProgram = 1;
	}

	//! From the machine of the player who flies: a program with the key (R3D_DecoyTrigger), in MANUAL only
	void RequestRelease()
	{
		RplComponent rpl = RplComponent.Cast(GetOwner().FindComponent(RplComponent));
		if (rpl && rpl.IsProxy())
			Rpc(RpcAsk_Release);
		else
			RpcAsk_Release();
	}

	protected ref R3D_CallLimit m_KeyLimit = new R3D_CallLimit(10, 4);	// presses taken from a pilot

	//! Only the pilot flying gets a call through to the server, and the server looks for itself whether that pilot can
	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Release()
	{
		if (!m_KeyLimit.TakeNow() || GetMode() != R3D_EDecoyMode.MANUAL)
			return;
		Vehicle vehicle = Vehicle.Cast(GetOwner());
		if (!vehicle || !R3D_CrewAccess.IsFit(vehicle.GetPilot()))
			return;
		SCR_DamageManagerComponent damage = SCR_DamageManagerComponent.Cast(vehicle.FindComponent(SCR_DamageManagerComponent));
		if (damage && damage.IsDestroyed())
			return;
		Release();
	}

	//! Server: everything, whatever the mode
	void Jettison()
	{
		if (!Replication.IsServer() || !WhyNotJettison().IsEmpty())
			return;
		m_bJettison = true;
		m_iLeftInProgram = m_iLoad;
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (Replication.IsServer())
			Control(owner);
		if (!m_aFlares.IsEmpty())
			Fly(timeSlice);
		if (!m_aDecoyed.IsEmpty())
			PullAway(timeSlice);
	}

	protected void Control(IEntity owner)
	{
		float now = Now();
		if (m_iLeftInProgram > 0 && now >= m_fNextRelease)
		{
			m_fNextRelease = now + m_fInterval;
			m_iLeftInProgram--;
			// power, mode, stock or height may have changed since the last one
			bool ready = WhyNotJettison().IsEmpty() && (m_bJettison || R3D_CrewAccess.IsFlownByAI(owner) || GetMode() != R3D_EDecoyMode.STANDBY);
			if (ready)
				Fire(owner);
			else
				m_iLeftInProgram = 0;
			if (m_iLeftInProgram == 0)
				m_bJettison = false;
		}
		if (now < m_fNextLook)
			return;
		m_fNextLook = now + 0.25;
		Refill();

		R3D_EDecoyMode mode = GetMode();
		bool ai = R3D_CrewAccess.IsFlownByAI(owner);
		if (ai)
			mode = R3D_EDecoyMode.AUTO;
		bool incoming;
		if (m_Receiver)
		{
			// also with an AI at the first pilot's seat and a player beside it
			bool look = mode != R3D_EDecoyMode.STANDBY && WhyNotJettison().IsEmpty();
			m_Receiver.WatchWithoutPlayer(look);
			if (look && (mode == R3D_EDecoyMode.AUTO || mode == R3D_EDecoyMode.SEMI))
			{
				array<IEntity> rounds = {};
				m_Receiver.GetIncoming(rounds);
				foreach (IEntity round : rounds)
				{
					if (!IsDecoyed(round))
						incoming = true;
				}
			}
		}
		bool burning = !m_aFlares.IsEmpty();
		if (incoming != m_bIncoming || burning != m_bBurning || ai != m_bAI)
		{
			m_bIncoming = incoming;
			m_bBurning = burning;
			m_bAI = ai;
			Replication.BumpMe();
		}
		if (incoming && mode == R3D_EDecoyMode.AUTO && now >= m_fNextAuto && m_iLeftInProgram == 0)
		{
			m_fNextAuto = now + m_fPause;
			m_iLeftInProgram = m_iProgram;
		}
	}

	protected void Refill()
	{
		if (m_iUsed == 0)
			return;
		if (!m_Controller || m_Controller.GetPowerStatus() || m_Controller.IsAnyEngineOn() || R3D_CrewAccess.IsMoving(GetOwner()))
		{
			m_fParked = 0;
			return;
		}
		m_fParked += 0.25;
		if (m_fParked < REFILL_TIME)
			return;
		m_fParked = 0;
		m_iUsed = 0;
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: one release
	protected void Fire(IEntity owner)
	{
		int count = Math.Min(m_aLaunchers.Count(), GetLeft());
		m_iUsed += count;
		Replication.BumpMe();
		vector velocity;
		if (owner.GetPhysics())
			velocity = owner.GetPhysics().GetVelocity();
		int seed = Math.RandomInt(1, 100000);
		Rpc(RpcDo_Fire, velocity, count, seed);
		RpcDo_Fire(velocity, count, seed);
		DrawAway(owner, count);
	}

	//! The flares themselves: each machine flies its own. A player who joins within their few seconds misses them.
	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Fire(vector velocity, int count, int seed)
	{
		IEntity owner = GetOwner();
		if (!m_aLaunchers)
			return;
		RandomGenerator random = new RandomGenerator();
		random.SetSeed(seed);	// the same scatter on every machine
		foreach (int i, R3D_DecoyLauncher launcher : m_aLaunchers)
		{
			if (i >= count)
				break;
			R3D_DecoyFlare flare = new R3D_DecoyFlare();
			flare.m_vPlace = owner.CoordToParent(launcher.m_vPlace);
			flare.m_vVelocity = velocity + owner.VectorToParent(launcher.m_vSpeed * random.RandFloatXY(1 - SCATTER, 1 + SCATTER));
			if (!System.IsConsoleApp() && !m_sEffect.IsEmpty())
			{
				ParticleEffectEntitySpawnParams params = new ParticleEffectEntitySpawnParams();
				params.TransformMode = ETransformMode.WORLD;
				vector along[4];
				Math3D.DirectionAndUpMatrix(flare.m_vVelocity.Normalized(), vector.Up, along);	// the smoke lies along the path
				along[3] = flare.m_vPlace;
				params.Transform = along;
				params.UseFrameEvent = true;
				flare.m_Effect = ParticleEffectEntity.SpawnParticleEffect(m_sEffect, params);
			}
			m_aFlares.Insert(flare);
		}
		if (m_sSound.IsEmpty() || System.IsConsoleApp())
			return;
		SoundComponent sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		if (sound)
			sound.SoundEvent(m_sSound);
	}

	protected void Fly(float timeSlice)
	{
		for (int i = m_aFlares.Count() - 1; i >= 0; i--)
		{
			R3D_DecoyFlare flare = m_aFlares[i];
			flare.m_fAge += timeSlice;
			if (flare.m_fAge > LIFE)
			{
				if (flare.m_Effect)
					SCR_ParticleHelper.StopParticleEmissionAndLights(flare.m_Effect);
				m_aFlares.Remove(i);
				continue;
			}
			flare.m_vVelocity = flare.m_vVelocity * Math.Max(1 - DRAG * timeSlice, 0) - vector.Up * (9.81 * timeSlice);
			flare.m_vPlace = flare.m_vPlace + flare.m_vVelocity * timeSlice;
			if (flare.m_Effect)
			{
				vector along[4];
				Math3D.DirectionAndUpMatrix(flare.m_vVelocity.Normalized(), vector.Up, along);
				along[3] = flare.m_vPlace;
				flare.m_Effect.SetWorldTransform(along);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsDecoyed(IEntity round)
	{
		foreach (R3D_DecoyedRound d : m_aDecoyed)
		{
			if (d.m_Round == round)
				return true;
		}
		return false;
	}

	//! Server: every projectile on its way that sees the new flares gets its chance
	protected void DrawAway(IEntity owner, int count)
	{
		if (!m_Receiver || m_aFlares.IsEmpty())
			return;
		array<IEntity> rounds = {};
		m_Receiver.GetIncoming(rounds);
		foreach (IEntity round : rounds)
		{
			if (IsDecoyed(round) || round.FindComponent(R3D_GuidedMissileComponent) || Math.RandomFloat01() >= m_fChance)
				continue;
			R3D_DecoyFlare flare = m_aFlares[m_aFlares.Count() - 1 - Math.RandomInt(0, count)];
			vector to = flare.m_vPlace - round.GetOrigin();
			float range = to.Length();
			if (range > SIGHT || range < 1 || vector.Dot(round.GetTransformAxis(2), to / range) < VIEW)
				continue;
			R3D_DecoyedRound d = new R3D_DecoyedRound();
			d.m_Round = round;
			d.m_Move = MissileMoveComponent.Cast(round.FindComponent(MissileMoveComponent));
			d.m_Flare = flare;
			if (d.m_Move)
			{
				BaseContainer source = d.m_Move.GetComponentSource(round);
				if (source)
					source.Get("Mass", d.m_fMass);
				if (d.m_fMass <= 0)
					d.m_fMass = 1;
			}
			m_aDecoyed.Insert(d);
			s_OnDecoyed.Invoke(round, owner, flare.m_vPlace);
		}
	}

	//! Server: steers them after their flare, harder than they steer themselves; past it they just fly on
	protected void PullAway(float timeSlice)
	{
		for (int i = m_aDecoyed.Count() - 1; i >= 0; i--)
		{
			R3D_DecoyedRound d = m_aDecoyed[i];
			if (!d.m_Round || !d.m_Move || d.m_Flare.m_fAge > LIFE)
			{
				m_aDecoyed.Remove(i);
				continue;
			}
			if (timeSlice <= 0)
				continue;
			vector velocity = d.m_Move.GetVelocity();
			float speed = velocity.Length();
			vector to = d.m_Flare.m_vPlace - d.m_Round.GetOrigin();
			float range = to.Length();
			if (speed < 1 || range < 1)
				continue;
			vector dir = velocity / speed;
			vector across = to - dir * vector.Dot(to, dir);
			float off = across.Length();
			if (off < 0.5 || vector.Dot(to, dir) <= 0)
				continue;
			// what it takes to turn onto the flare in half the time left
			float time = Math.Max(range / speed * 0.5, 0.1);
			float pull = Math.Min(2 * off / (time * time), PULL);
			d.m_Move.AddForce(across * (pull * d.m_fMass / off));
		}
	}

	//------------------------------------------------------------------------------------------------
	override bool TextField(string f, out string text)
	{
		if (!f.StartsWith("DECOY"))
			return false;
		text = "";
		if (f == "DECOYS")
			text = GetLeft().ToString();
		else if (f == "DECOYMODE")
		{
			R3D_EDecoyMode mode = GetMode();
			if (m_bAI)
				mode = R3D_EDecoyMode.AUTO;
			switch (mode)
			{
				case R3D_EDecoyMode.STANDBY: text = "STBY"; break;
				case R3D_EDecoyMode.MANUAL: text = "MAN"; break;
				case R3D_EDecoyMode.SEMI: text = "SEMI"; break;
				case R3D_EDecoyMode.AUTO: text = "AUTO"; break;
				case R3D_EDecoyMode.BYPASS: text = "BYP"; break;
			}
		}
		else if (m_bBurning)
			text = "FLARES";
		else if (m_bIncoming && GetLeft() > 0 && GetMode() == R3D_EDecoyMode.SEMI && R3D_RadarWarningReceiverComponent.IsLocalPlayerFlying(GetOwner()))
			text = "RELEASE?";
		return true;
	}
}

//! Releases decoy flares: a program, or all of them
class R3D_DecoyAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.CheckBox, "Releases everything, in any mode")]
	protected bool m_bJettison;

	[Attribute("", UIWidgets.EditBox, "Vehicle signal of a cover that must be open first; empty for none")]
	protected string m_sCover;

	protected R3D_DecoyFlareComponent m_Decoys;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Decoys = R3D_DecoyFlareComponent.Cast(pOwnerEntity.FindComponent(R3D_DecoyFlareComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Decoys || !R3D_CrewAccess.TakeAction(pOwnerEntity))
			return;
		if (m_bJettison)
			m_Decoys.Jettison();
		else
			m_Decoys.Release();
	}

	override bool GetActionNameScript(out string outName)
	{
		if (!m_Decoys || !GetUIInfo())
			return false;
		outName = string.Format("%1 (%2 left)", WidgetManager.Translate(GetUIInfo().GetName()), m_Decoys.GetLeft());
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (why.IsEmpty() && !m_Decoys)
			why = "#R3D-UI_NotAvailable";
		if (why.IsEmpty() && !m_bJettison)
			why = m_Decoys.WhyNotRelease();
		if (why.IsEmpty() && m_bJettison)
			why = m_Decoys.WhyNotJettison();
		if (why.IsEmpty() && !m_sCover.IsEmpty() && !R3D_SignalToggleAction.IsOn(R3D_CrewAccess.ControllerOf(GetOwner()), SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent)), m_sCover))
			why = "Open the cover first";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
