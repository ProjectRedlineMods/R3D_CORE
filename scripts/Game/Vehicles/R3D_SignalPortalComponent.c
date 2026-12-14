[BaseContainerProps(), BaseContainerCustomStringTitleField("Portal signal")]
class R3D_PortalSignal
{
	[Attribute("", UIWidgets.EditBox, "Vehicle signal that moves the part, e.g. RampMain")]
	string m_sSignal;

	[Attribute("0", UIWidgets.EditBox, "Signal value when the part is closed (portal opening 0), e.g. 35 for a ramp angle")]
	float m_fClosedValue;

	[Attribute("1", UIWidgets.EditBox, "Signal value when the part is fully open (portal opening 1)")]
	float m_fOpenValue;

	int m_iSignal = -1;
}

[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sPortalName")]
class R3D_SignalPortal
{
	[Attribute("", UIWidgets.EditBox, "Portal object name in the model, e.g. PRT_Ramp")]
	string m_sPortalName;

	[Attribute("", UIWidgets.Object, "Signals of the parts that cover the portal. The most open one sets the opening")]
	ref array<ref R3D_PortalSignal> m_aSignals;

	int m_iPortal = -1;
	int m_iAperture = -1;
	float m_fOpening = -1;
}

[ComponentEditorProps(category: "R3D/Vehicles", description: "Opens light portals from animation signals, for parts that are not compartment doors (ramps, hatches)")]
class R3D_SignalPortalComponentClass : ScriptGameComponentClass
{
}

//! Compartment doors drive their portals through AnimVehicleLightPortal; parts moved by plain signals (a cargo
//! ramp, a tail door) do not. This component maps those signals onto the portal opening of the vehicle's
//! VehicleLightPortalComponent, so light and sound pass while the part is open.
//! Visual and audio only: runs on every machine from the replicated signals and does nothing on a dedicated server.
class R3D_SignalPortalComponent : ScriptGameComponent
{
	[Attribute("", UIWidgets.Object, "Portals and the signals that open them")]
	protected ref array<ref R3D_SignalPortal> m_aPortals;

	protected SignalsManagerComponent m_Signals;
	protected WorldSubsceneComponent m_Subscene;
	protected bool m_bBound;

	//------------------------------------------------------------------------------------------------
	//! A plain ScriptComponent gets no EOnFrame on a remote proxy (see R3D_AircraftFrameComponent), so for a
	//! passenger of an aircraft another machine owns the portals never opened. The frame code is visual and audio
	//! only (local portal opening from the replicated signals), so it runs on every machine.
	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !m_aPortals || m_aPortals.IsEmpty())
			return;

		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		m_Subscene = WorldSubsceneComponent.Cast(owner.FindComponent(WorldSubsceneComponent));
		if (!m_Signals || !m_Subscene)
			return;

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	//! The subscene is built after OnPostInit, so portals and signals are looked up on the first frame
	protected void Bind()
	{
		m_bBound = true;
		foreach (R3D_SignalPortal portal : m_aPortals)
		{
			int idx = m_Subscene.FindPortalByName(portal.m_sPortalName);
			if (idx < 0 || idx >= 0xFFFF)
			{
				Print(string.Format("R3D_SignalPortalComponent: no portal %1 on %2", portal.m_sPortalName, GetOwner()), LogLevel.WARNING);
				continue;
			}

			int aperture = m_Subscene.RegisterApertureByPortalId(idx);
			if (aperture < 0 || aperture >= 0xFF)
				continue;

			portal.m_iPortal = idx;
			portal.m_iAperture = aperture;
			if (portal.m_aSignals)
			{
				foreach (R3D_PortalSignal sig : portal.m_aSignals)
				{
					sig.m_iSignal = m_Signals.FindSignal(sig.m_sSignal);
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bBound)
			Bind();

		foreach (R3D_SignalPortal portal : m_aPortals)
		{
			if (portal.m_iAperture < 0 || !portal.m_aSignals)
				continue;

			float opening = 0;
			foreach (R3D_PortalSignal sig : portal.m_aSignals)
			{
				if (sig.m_iSignal < 0)
				{
					sig.m_iSignal = m_Signals.FindSignal(sig.m_sSignal);
					if (sig.m_iSignal < 0)
						continue;
				}

				float range = sig.m_fOpenValue - sig.m_fClosedValue;
				if (range == 0)
					continue;

				float v = Math.Clamp((m_Signals.GetSignalValue(sig.m_iSignal) - sig.m_fClosedValue) / range, 0, 1);
				opening = Math.Max(opening, v);
			}

			if (Math.AbsFloat(opening - portal.m_fOpening) < 0.005)
				continue;

			portal.m_fOpening = opening;
			m_Subscene.SetPortalOpening(portal.m_iPortal, portal.m_iAperture, opening);
		}
	}
}
