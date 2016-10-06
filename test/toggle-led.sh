for (( i=0 ; i<10000 ; i++ ))
do
  python ../../aws/w2.py $1/control "red on"
  sleep 1
  python ../../aws/w2.py $1/control "red off"
  sleep 1
done

