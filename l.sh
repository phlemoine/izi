if [ $# -eq 1 ]; then
  cnt=$1
else
  cnt=10
fi

for (( i=0 ; i<$cnt ; i++ ))
do
../../aws/w2.py thing42/control test:colr
../../aws/w2.py thing42/control hllo.wav
sleep 1
read -p "enter to continue"
../../aws/w2.py thing42/control test:colg
../../aws/w2.py thing42/control hllo.wav
read -p "enter to continue"
done

../../aws/w2.py thing42/control test:rgb0x000000
