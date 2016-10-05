if [ $# -eq 1 ]; then
  cnt=$1
else
  cnt=10
fi

for (( i=0 ; i<$cnt ; i++ ))
do
../../aws/w2.py thing42/control hllo.wav
sleep 3

done

../../aws/w2.py thing42/control test:rgb0x000000
