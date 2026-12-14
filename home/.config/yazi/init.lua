local entity_padding = Entity.padding
function Entity:padding()
	if th.indicator.padding.open == " " then
		return " "
	end
	return entity_padding(self)
end

local linemode_padding = Linemode.padding
function Linemode:padding()
	if th.indicator.padding.close == " " then
		return " "
	end
	return linemode_padding(self)
end
