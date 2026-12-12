class R3D_AircraftFrameComponentClass : ScriptGameComponentClass
{
}

//! Base for aircraft components that work every frame on every machine: what players see and hear (propellers,
//! engine sound, HUD, screens, cockpit levers, touchdown smoke), not only on the machine simulating the aircraft.
//!
//! The engine calls EOnFrame / EOnSimulate of a component on a remote proxy (any client that does not own the
//! aircraft: a passenger, or anyone watching one flown by the server or another player) only when the component is a
//! ScriptGameComponent that answers true to OnTicksOnRemoteProxy. A plain ScriptComponent, or a game component
//! left at the default, never gets them there: the propellers stood still, the engines were silent outside, and the
//! HUD and screens stayed dark for passengers, while everything worked for the pilot and in single player.
class R3D_AircraftFrameComponent : ScriptGameComponent
{
	override event protected bool OnTicksOnRemoteProxy()
	{
		return true;
	}
}