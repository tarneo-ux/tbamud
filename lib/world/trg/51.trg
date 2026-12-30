#5100
The pit of the full spiders - 5143~
2 g 100
~
* The spiders take nine tenths of your health, and bring you back up.
wait 4 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if !%target.is_pc%
    %teleport% %target% 5145
  elseif %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% The spiders do their duty. Then they pick you up, very gently, and carry you back.
    %teleport% %target% 5145
    %force% %target% look
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#5101
Magic User - 5103, 5104, 5107, 5108~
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
#5102
Goblin's small talk~
0 b 1
~
switch %random.3%
  case 1
    %echo% A goblin whispers, 'After you.' Another goblin whispers, 'No, no. After YOU.'
  break
  case 2
    %echo% One of the goblins snores, and says 'snore' as well, to be on the safe side.
  break
  case 3
    %echo% A goblin whispers, 'Has it gone?' Seven goblins whisper, 'SHH!'
  break
done
~
#5103
Commoner's small talk~
0 b 2
~
switch %random.3%
  case 1
    set who %self.room.people%
    while %who%
      if %who.is_pc% && %who.race% == Drow
        set kin %who%
      end
      set who %who.next_in_room%
    done
    if %kin% && %random.2% == 1
      say You've been away for AGES. Your mother has been asking. She's asked with a KNIFE.
    else
      emote looks behind him, and then behind you.
    end
  break
  case 2
    say It's my turn until the end of the year. Is it the end of the year?
  break
  case 3
    emote looks up at the webs, and quickly down again.
  break
done
~
#5104
Warrior's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote puts a knife behind his back, and whistles.
  break
  case 2
    say I'm not plotting. Who says that I'm plotting? Is it HIM?
  break
done
~
#5105
Priestess's small talk~
0 b 2
~
switch %random.2%
  case 1
    say You there! And YOU there! And whoever's behind the statue!
  break
  case 2
    emote sings, 'And then the web comes down', and waits, and looks up.
  break
done
~
#5106
Master's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Again! No. AGAIN.
  break
  case 2
    say Nobody leaves until somebody has finished. ANYBODY.
  break
done
~
#5107
Weaponsmaster's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote gives his shadow some good advice.
  break
  case 2
    say Left foot. LEFT foot. No, the other left foot.
  break
done
~
#5108
Matron Mother's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Is that my daughter? Stand up straight. If you're going to stab me, then stab me PROPERLY.
  break
  case 2
    set who %self.room.people%
    while %who%
      if %who.is_pc% && %who.race% == Drow
        set kin %who%
      end
      set who %who.next_in_room%
    done
    if %kin% && %random.2% == 1
      say One of ours! Good. Who's your mother? Is she tired, too?
    else
      emote drinks something green, thinks about it, and puts a small label on the cup.
    end
  break
  case 3
    say I was going to have a garden. It was going to be all mushrooms.
  break
done
~
#5109
First Matron's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote looks at the door, and at a letter, and at the door again.
  break
  case 2
    say Has a lady come? She'd be rather large. She'd have a map.
  break
done
~
#5110
Spider-folk's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote looks up into the web, where it's highest, and flexes four of eight feet.
  break
  case 2
    emote stamps, one foot after the other. It takes a while.
  break
done
~
#5111
Veiled One's small talk~
0 b 4
~
switch %random.2%
  case 1
    emote stands before the lamp, and doesn't look at it.
  break
  case 2
    %echo% A voice says, from very far up, 'What day is it?' The Veiled One says, 'The last one, my lady.'
  break
done
~
$~
