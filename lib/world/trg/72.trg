#7200
Magic User - 7009, 7200-7202~
0 k 10
~
switch %actor.level%
  case 1
  case 2
  case 3
  break
  case 4
    dg_cast 'magic missile' %actor%
  break
  case 5
    dg_cast 'chill touch' %actor%
  break
  case 6
    dg_cast 'burning hands' %actor%
  break
  case 7
  case 8
    dg_cast 'shocking grasp' %actor%
  break
  case 9
  case 10
  case 11
    dg_cast 'lightning bolt' %actor%
  break
  case 12
    dg_cast 'color spray' %actor%
  break
  case 13
    dg_cast 'energy drain' %actor%
  break
  case 14
    dg_cast 'curse' %actor%
  break
  case 15
    dg_cast 'poison' %actor%
  break
  case 16
    if %actor.align% > 0
      dg_cast 'dispel good' %actor%
    else
      dg_cast 'dispel evil' %actor%
    end
 break
  case 17
  case 18
    dg_cast 'call lightning' %actor%
  break
  case 19
  case 20
  case 21
  case 22
    dg_cast 'harm' %actor%
  break
  default
    dg_cast 'fireball' %actor%
  break
done
~
#7201
Wererat's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Wipe your feet. This is a TOWN.
  break
  case 2
    emote sniffs at your pockets, and sighs.
  break
  case 3
    say Don't go in the library. My uncle went in the library. Now he says he's a spoon.
  break
done
~
#7202
Master rememberer's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Hold still. I only want to know what your mother used to sing.
  break
  case 2
    emote straightens the paper face, and it comes loose at one corner.
  break
  case 3
    say Nothing should ever be lost. Nothing. Not even you.
  break
done
~
#7203
Junior rememberer's small talk~
0 b 3
~
switch %random.2%
  case 1
    say I had a name when I started here. It is on a jar somewhere.
  break
  case 2
    emote draws a small, worried mouth on a paper mask.
  break
done
~
#7204
Mayor's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Is it spring yet?
  break
  case 2
    emote straightens a gold chain with one enormous claw.
  break
  case 3
    say You may kiss the tail. Mind the draft.
  break
done
~
#7205
Fire Room - 7284~
2 g 100
~
* Burns whoever comes in, and then throws them back out into the hallway.
wait 3 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    %send% %target% The flames look into your face, shake their heads, and throw you out!
    set burn %target.hitp%
    eval burn %burn% / 2
    if %burn% > 0
      %damage% %target% %burn%
    end
    %teleport% %target% 7283
    %force% %target% look
  elseif %target.is_pc% == 0
    %teleport% %target% 7283
  end
  set target %next%
done
~
$~
