#7900
Near Death Trap Fall - 7920~
2 bg 100
~
* It takes nine tenths of what the player has left, at the road crossing.
wait 4 sec
%echo% The road crossing is coming up to meet you.  It's very keen.
wait 2 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc%
    if %target.level% < 31
      set hurt %target.hitp%
      eval hurt %hurt% * 9 / 10
      %send% %target% You HIT THE GROUND WITH A SPLUTCH, and it's only by the grace of the gods. One of them calls down, 'Sorry!  SORRY!'
      %teleport% %target% 3120
      %force% %target% look
      if %hurt% > 0
        %damage% %target% %hurt%
      end
    end
  else
    %teleport% %target% 3120
  end
  set target %next%
done
~
#7901
Cityguard - 7900~
0 b 50
~
if !%self.fighting%
  set actor %random.char%
  if %actor%
    if %actor.is_killer%
      emote screams 'HEY!!!  You're one of those PLAYER KILLERS!!!!!!'
      kill %actor.name%
    elseif %actor.is_thief%
      emote screams 'HEY!!!  You're one of those PLAYER THIEVES!!!!!!'
      kill %actor.name%
    elseif %actor.cha% < 6
      %send% %actor% %self.name% spits in your face.
      %echoaround% %actor% %self.name% spits in %actor.name%'s face.
    end
    if %actor.fighting%
      eval victim %actor.fighting%
      if %actor.align% < %victim.align% && %victim.align% >= 0
        emote screams 'PROTECT THE INNOCENT!  BANZAI!  CHARGE!  ARARARAGGGHH!'
        kill %actor.name%
      end
    end
  end
end
~
#7902
Grand Knight's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Can I help you up? Can I help you down? Is there ANYTHING?
  break
  case 2
    say You've just missed him, I'm afraid. He was here a moment ago. He's got one slipper on.
  break
  case 3
    emote puts a parcel straight, and turns the eye to the wall.
  break
done
~
#7903
Larder rat's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote sniffs at a bit of mold, and closes her eyes, and sighs.
  break
  case 2
    emote rolls a cheese along, and stops for a rest, and pats it.
  break
done
~
#7904
Cleaver's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote sharpens one hand on another hand, and then swaps.
  break
  case 2
    emote looks at its bowl, and at you, and at its bowl.
  break
done
~
$~
