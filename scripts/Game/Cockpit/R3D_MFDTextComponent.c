//! Arma Reforger: base for aircraft systems that print their own MFD text fields, such as a navigation computer.
//! Aircraft mods extend it; R3D_AircraftFlightData asks every one on the aircraft for a field it does not know itself.
[ComponentEditorProps(category: "R3D/Cockpit", description: "Aircraft system that supplies MFD text fields")]
class R3D_MFDTextComponentClass : R3D_AircraftFrameComponentClass
{
}

class R3D_MFDTextComponent : R3D_AircraftFrameComponent
{
	//! The text of field f, e.g. "INS_3"; false when the field is not this component's
	bool TextField(string f, out string text)
	{
		return false;
	}
}
