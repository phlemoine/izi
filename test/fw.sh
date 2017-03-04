
ssh -i ~/.ssh/Izikeypair.pem ec2-54-234-193-39.compute-1.amazonaws.com ls dev/izi8266/firmware -l
exit 1

scp -i ~/.ssh/Izikeypair.pem ec2-54-234-193-39.compute-1.amazonaws.com:dev/izi8266/firmware/izi8266.bin firmware/
sudo cp firmware/izi8266.bin /var/www/html/things/$1/izi.bin


echo "download and copy FW to flash and run it ($1)"
../../aws/w2.py $1/control fota:izi.bin
 
