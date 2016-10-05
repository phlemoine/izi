rnd=`shuf -i 1000-9999 -n 1`
echo $rnd
sudo cp test/download-test.wav /var/www/html/thing42/$rnd.wav
if [ "$1" == "play" ]; then
  python ../../aws/w2.py thing42/control $rnd.wav
else
  python ../../aws/w2.py thing42/control test:dwlf$rnd.wav
fi

