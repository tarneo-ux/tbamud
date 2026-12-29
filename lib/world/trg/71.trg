#7100
Near Death Trap Mid-Air - 7114, 7190~
2 g 100
~
* A fall takes nearly all of your health, and ends beside the pool below.
wait 1 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% - 1
    %send% %target% You hit the water so hard that you see stars, and crawl out onto a rock.
    if %hurt% > 0
      %damage% %target% %hurt%
    end
    %teleport% %target% 7100
    %force% %target% look
    %send% %target% Watch your step next time.
  elseif %target.is_pc% == 0
    %teleport% %target% 7100
  end
  set target %next%
done
~
$~
