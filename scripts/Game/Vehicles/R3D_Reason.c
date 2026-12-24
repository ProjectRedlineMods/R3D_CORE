//! Why something cannot be done, as one text that can be sent to another machine: a text key and up to two numbers. The
//! machine that shows it puts it into its player's language. Arma Reforger.
class R3D_Reason
{
	//! "#key" and its numbers, as key|number|number
	static string Make(string key, float a, float b = 0)
	{
		return string.Format("%1|%2|%3", key, a, b);
	}

	//! In this player's language. A plain key or text works too.
	static string Show(string reason)
	{
		array<string> parts = {};
		reason.Split("|", parts, false);
		if (parts.Count() != 3)
			return WidgetManager.Translate(reason);
		return WidgetManager.Translate(parts[0], parts[1], parts[2]);
	}
}
