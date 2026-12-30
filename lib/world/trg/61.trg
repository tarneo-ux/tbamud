#6100
Near Death Trap Spiders - 6131~
2 g 100
~
* The spiders take nine tenths of your health. You can still climb out.
wait 3 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% The spiders wrap you up, argue about the label, and drop you. Climb UP, quick!
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#6101
Magic user - 6112, 6114-6117~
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
#6102
Snake Bite - 6113~
0 k 10
~
%send% %actor% %self.name% bites you!
%echoaround% %actor% %self.name% bites %actor.name%.
dg_cast 'poison' %actor%
~
#6103
Ancient tree's small talk, one~
0 b 3
~
switch %random.3%
  case 1
    say Is... it... windy... yet...
  break
  case 2
    emote creaks from top to bottom, and nothing happens.
  break
  case 3
    say I... have... had... my... turn...
  break
done
~
#6104
Ancient tree's small talk, two~
0 b 3
~
switch %random.3%
  case 1
    say Little... one... do... you... have... an... axe...
  break
  case 2
    emote lets go of one leaf, and watches it all the way down.
  break
  case 3
    say They... sing... so... nicely... Tell... them... to... stop...
  break
done
~
#6105
Green dragon's small talk~
0 b 3
~
switch %random.3%
  case 1
    say ONE hole! In the roof! Is that so much to ask?
  break
  case 2
    emote blows on her toes. The moss catches fire. It doesn't help.
  break
  case 3
    say What was it like out there today? Was it... was it YELLOW?
  break
done
~
#6106
Old Burr's small talk~
0 b 3
~
switch %random.3%
  case 1
    say That's Marjorie. Don't lean on her. She's had a long century.
  break
  case 2
    emote turns three somersaults, and bows to a tree.
  break
  case 3
    say Best joke in the woods, this is. The druids have saved EVERYTHING. Ha! Ha.
  break
done
~
#6107
Elder druid's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Listen to them, up there. Not one of them will ever have to fall.
  break
  case 2
    emote waters a root, very tenderly.
  break
  case 3
    say They are so quiet now. I think that they must be happy.
  break
done
~
#6108
Isha's small talk~
0 b 3
~
switch %random.3%
  case 1
    say The queen and I are talking, traveler. Drink your tea, or be it.
  break
  case 2
    emote folds a map, and puts it away under her cloak.
  break
  case 3
    say Somebody has been opening doors in my city. From the INSIDE.
  break
done
~
$~
