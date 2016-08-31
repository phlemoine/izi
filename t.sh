for (( ; ; ))
do
  echo "increase file size by 1460 bytes"
  cat socket.files/1460.txt >>/var/www/html/sampledir/test.txt 
  sleep 180
done

