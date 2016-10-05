if [ $# -eq 1 ]; then
mysql -u root izi -e "update messages set reserved=1;"
mysql -u root izi -e "insert into messages set message=\"$1\",friend_id=2;"

../../izi-server/gen_audio/gen.sh
../../izi-server/hello/read_msg.sh

mysql -u root izi -e "update messages set reserved=null;"

fi


../../izi-server/hello/read_msg.sh
