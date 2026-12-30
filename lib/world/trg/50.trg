#5000
Rickety Rope Bridge - 5062~
2 g 100
~
* The fall takes nine tenths of your health. You can climb back up.
wait 2 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% You land on the rocks! It hurts nearly everywhere. You can climb back up to the WEST.
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#5001
Magic User - 5004, 5010, 5014~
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
#5002
Brass Dragon Guard - 5005~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == west
  * Stop everyone!
  return 0
  %send% %actor% %self.name% puts his tail across the tunnel. 'Leaving? But we've only just MET!'
  %echoaround% %actor% %self.name% puts his tail across the tunnel, in front of %actor.name%.
end
~
#5003
Dervish's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Have you seen a man who looks like me? He's just ahead.
  break
  case 2
    emote puts his foot into a footprint. It fits.
  break
  case 3
    say Heel is home. Toe is away. Or was it the other way around?
  break
done
~
#5004
Large dervish's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Mind the feet! Walk BESIDE them!
  break
  case 2
    emote picks a leaf out of a footprint, very carefully.
  break
done
~
#5005
Brass dragon's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Do sit down! Tea? Sugar? Last words?
  break
  case 2
    say Somebody nice went by once. He was delicious.
  break
  case 3
    emote dusts the second chair with the end of his tail.
  break
done
~
#5006
Nomad leader's small talk~
0 b 3
~
switch %random.3%
  case 1
    say We leave when the sun is down. Not before.
  break
  case 2
    emote looks at the dates, and then looks away again.
  break
  case 3
    say A man came by, and asked for a place with no way out. I had thought that he was joking.
  break
done
~
#5007
Nomad commander's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Has it seemed to you that it's a long afternoon?
  break
  case 2
    emote measures his own shadow with his boot, and writes it down.
  break
done
~
#5008
Traveler's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Is it true that nothing ever breaks there?
  break
  case 2
    say My sister wrote. She says that it's perfect. She writes it every time.
  break
  case 3
    emote ties her boots again. They were tied.
  break
done
~
#5009
Bone dragon's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote lies down, and shuts its eyes, and gets up again.
  break
  case 2
    say I had one week. It was so quiet.
  break
done
~
#5010
Mushroom priest's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote puffs, and waits, and looks at the bare ground.
  break
  case 2
    emote bows to the lamp, and the others all bow, too.
  break
done
~
#5011
Dark dwarf's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Five more minutes. Then it's home, and boots off.
  break
  case 2
    emote hits the rock, and catches what falls, and puts it in a bag.
  break
  case 3
    say That's a good lamp, that. I hate it.
  break
done
~
#5012
Camel's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote spits. It's a very good shot.
  break
  case 2
    emote chews, and looks at your hat.
  break
done
~
$~
