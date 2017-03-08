rnd=`shuf -i 1000-9999 -n 1`
echo $rnd
sudo cp test/download-test.wav /var/www/html/$1/$rnd.wav
if [ "$2" == "play" ]; then
  python ../../aws/w2.py $1/control play:$rnd.wav
else
  python ../../aws/w2.py $1/control file:dwlf$rnd.wav
fi

