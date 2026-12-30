#5200
The two falls - 5245, 5249~
2 g 100
~
* The fall takes nine tenths of your health, and you land in the room below.
wait 2 sec
if %self.vnum% == 5245
  set below 5237
else
  set below 5241
end
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% You land at the bottom! It hurts nearly everywhere.
    %teleport% %target% %below%
    %force% %target% look
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#5201
Magic User - 5200, 5201, 5209~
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
#5202
Samira's small talk~
0 b 6
~
switch %random.4%
  case 1
    say Is that everybody? Is that the LAST of them?
  break
  case 2
    emote makes a stroke on the wall with a bit of chalk, and it's half as long as the others.
  break
  case 3
    say Go on, go ON! I'll be right behind you!
  break
  case 4
    emote pulls the red coat closer, and doesn't seem to know that it's there.
  break
done
~
#5203
Lizard's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote flicks his tongue at your boot.
  break
  case 2
    emote looks at you, and then at an empty dish.
  break
done
~
#5204
Great Eye's small talk~
0 b 4
~
switch %random.2%
  case 1
    emote looks at you, and at your sword, and at your left boot, and the boot goes hot.
  break
  case 2
    emote shuts all of its eyes for a moment. It gets dark, and there's a sort of sigh.
  break
done
~
#5205
Samira answers - 5210~
0 d 1
father sultan gate thalos hassan eye samira~
wait 1 sec
if %speech% /= father || %speech% /= sultan
  say My father? He's out. I sent him out with the children. He was the last one to go.
  wait 3 sec
  say He came back once. He had a door on his back. I said, not NOW, Father!
  wait 3 sec
  say If you see him, tell him that I'm right behind him.
elseif %speech% /= new thalos
  say New? What's wrong with this one?
  wait 3 sec
  emote looks at the smoke for a moment, and then very quickly at you.
  say They got there, then. All of them. Good. GOOD. Don't tell me yet. I'll lose count.
elseif %speech% /= eye
  say It came in by the roof. Don't look at it. If you've got to look at it, then don't stop hitting it.
elseif %speech% /= hassan
  say Is he still furious? He'll make a fine captain. He worries.
else
  say I only have to hold it until the last one is through.
  wait 3 sec
  emote looks past you, down the empty street.
end
~
$~
